#include "managers/MessManager.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <unordered_set>

MessManager::MessManager(const std::string& dataDir)
    : menuIndex(64),
      deadlineIndex(16),
      preferenceIndex(128),
      countIndex(128),
      repository(dataDir),
      initializedAt(0),
      finalizedAt(0),
      tzOffsetMinutes(MessRepository::DEFAULT_TZ_OFFSET_MINUTES),
      initialized(false) {
    knownStudentIds.insert("STU-101");
    knownStudentIds.insert("STU-102");
    knownStudentIds.insert("STU-103");
    knownWardenIds.insert("WRD-01");
}

bool MessManager::rebuildIndices(std::string& errorMessage) {
    menuIndex.clear();
    deadlineIndex.clear();
    preferenceIndex.clear();
    countIndex.clear();

    for (std::size_t i = 0; i < menuEntries.size(); ++i) {
        if (!menuEntries[i].isValid()) {
            errorMessage = "Invalid menu entry during index build.";
            return false;
        }
        if (!menuIndex.insert(menuEntries[i].getKey(), i)) {
            errorMessage = "Duplicate menu slot '" + menuEntries[i].getKey() + "'.";
            return false;
        }
    }

    for (std::size_t i = 0; i < deadlines.size(); ++i) {
        if (!deadlines[i].isValid()) {
            errorMessage = "Invalid meal deadline during index build.";
            return false;
        }
        if (!deadlineIndex.insert(deadlines[i].getMeal(), i)) {
            errorMessage = "Duplicate meal deadline '" + deadlines[i].getMeal() + "'.";
            return false;
        }
    }

    for (std::size_t i = 0; i < preferences.size(); ++i) {
        if (!preferences[i].isValid()) {
            errorMessage = "Invalid meal preference during index build.";
            return false;
        }
        if (!preferenceIndex.insert(preferences[i].getKey(), i)) {
            errorMessage = "Duplicate meal preference '" + preferences[i].getKey() + "'.";
            return false;
        }
    }

    for (std::size_t i = 0; i < finalizedCounts.size(); ++i) {
        if (!finalizedCounts[i].isValid()) {
            errorMessage = "Invalid finalized count record during index build.";
            return false;
        }
        if (!countIndex.insert(finalizedCounts[i].getKey(), i)) {
            errorMessage = "Duplicate finalized count '" + finalizedCounts[i].getKey() + "'.";
            return false;
        }
    }

    return true;
}

bool MessManager::saveStateWithRollback(const std::vector<MessMenuEntry>& prevMenu,
                                        const std::vector<MealDeadline>& prevDeadlines,
                                        const std::vector<MealPreference>& prevPrefs,
                                        const std::vector<MealCountRecord>& prevCounts,
                                        std::time_t prevInitializedAt,
                                        std::time_t prevFinalizedAt,
                                        int prevTzOffsetMinutes,
                                        std::string& errorMessage) {
    if (!repository.saveAll(menuEntries, deadlines, preferences, finalizedCounts,
                            initializedAt, finalizedAt, tzOffsetMinutes, errorMessage)) {
        menuEntries = prevMenu;
        deadlines = prevDeadlines;
        preferences = prevPrefs;
        finalizedCounts = prevCounts;
        initializedAt = prevInitializedAt;
        finalizedAt = prevFinalizedAt;
        tzOffsetMinutes = prevTzOffsetMinutes;
        std::string ignored;
        rebuildIndices(ignored);
        return false;
    }
    return true;
}

int MessManager::computeDemandAtCutoff(const std::string& mealDate,
                                       const std::string& meal,
                                       std::time_t cutoffAt,
                                       std::time_t serviceAt,
                                       const RoomManager& roomManager,
                                       const LeaveManager& leaveManager) const {
    // 1. Reconstruct eligible resident student population strictly active at cutoffAt
    std::unordered_set<std::string> eligibleResidents;
    const std::vector<RoomAllocation> allAllocs = roomManager.getAllAllocations();
    for (const RoomAllocation& alloc : allAllocs) {
        if (alloc.getStartAt() <= cutoffAt &&
            (alloc.getEndAt() == 0 || alloc.getEndAt() > cutoffAt)) {
            eligibleResidents.insert(alloc.getStudentId());
        }
    }

    int expected = 0;
    for (const std::string& studentId : eligibleResidents) {
        bool optedOut = false;
        std::size_t prefIdx = 0;
        if (preferenceIndex.find(MealPreference::makeKey(studentId, mealDate, meal), prefIdx)) {
            const MealPreference& pref = preferences[prefIdx];
            if (pref.getUpdatedAt() < cutoffAt && !pref.isAttending()) {
                optedOut = true;
            }
        }

        // Half-open [departureAt, returnAt) leave approved at or before cutoffAt
        const bool onApprovedLeave =
            leaveManager.hasApprovedLeaveForMeal(studentId, serviceAt, cutoffAt);

        // Subtract at most once per student (no double-counting when both apply)
        if (!optedOut && !onApprovedLeave) {
            ++expected;
        }
    }
    return expected;
}

bool MessManager::initialize(const RoomManager& roomManager,
                             const LeaveManager& leaveManager,
                             std::string& errorMessage,
                             std::time_t now) {
    errorMessage.clear();
    if (!roomManager.isInitialized() || !leaveManager.isInitialized()) {
        errorMessage = "RoomManager and LeaveManager must be initialized before MessManager.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid initialization timestamp.";
        return false;
    }

    std::vector<MessMenuEntry> loadedMenu;
    std::vector<MealDeadline> loadedDeadlines;
    std::vector<MealPreference> loadedPrefs;
    std::vector<MealCountRecord> loadedCounts;
    std::time_t loadedInitAt = 0;
    std::time_t loadedFinAt = 0;
    int loadedTz = MessRepository::DEFAULT_TZ_OFFSET_MINUTES;

    bool needPersistInit = false;
    if (!repository.loadAll(loadedMenu, loadedDeadlines, loadedPrefs, loadedCounts,
                            loadedInitAt, loadedFinAt, loadedTz, errorMessage, now, &needPersistInit)) {
        return false;
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    menuEntries.swap(loadedMenu);
    deadlines.swap(loadedDeadlines);
    preferences.swap(loadedPrefs);
    finalizedCounts.swap(loadedCounts);
    initializedAt = loadedInitAt;
    finalizedAt = loadedFinAt;
    tzOffsetMinutes = loadedTz;

    if (!rebuildIndices(errorMessage)) {
        menuEntries = prevMenu;
        deadlines = prevDeadlines;
        preferences = prevPrefs;
        finalizedCounts = prevCounts;
        initializedAt = prevInit;
        finalizedAt = prevFin;
        tzOffsetMinutes = prevTz;
        std::string ignored;
        rebuildIndices(ignored);
        return false;
    }

    initialized = true;
    if (needPersistInit) {
        if (!repository.saveAll(menuEntries, deadlines, preferences, finalizedCounts,
                                initializedAt, finalizedAt, tzOffsetMinutes, errorMessage)) {
            initialized = false;
            return false;
        }
    }
    return finalizeDueMealCounts(now, roomManager, leaveManager, errorMessage);
}

bool MessManager::isInitialized() const { return initialized; }
std::time_t MessManager::getInitializedAt() const { return initializedAt; }
std::time_t MessManager::getFinalizedAt() const { return finalizedAt; }
int MessManager::getTzOffsetMinutes() const { return tzOffsetMinutes; }

void MessManager::registerKnownStudent(const std::string& studentId) {
    if (!studentId.empty()) {
        knownStudentIds.insert(studentId);
    }
}

void MessManager::registerKnownWarden(const std::string& wardenId) {
    if (!wardenId.empty()) {
        knownWardenIds.insert(wardenId);
    }
}

bool MessManager::isKnownStudent(const std::string& studentId) const {
    return knownStudentIds.count(studentId) > 0;
}

bool MessManager::isKnownWarden(const std::string& wardenId) const {
    return knownWardenIds.count(wardenId) > 0;
}

void MessManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

void MessManager::setSimulateMidCommitCrash(bool shouldCrash) {
    repository.setSimulateMidCommitCrash(shouldCrash);
}

void MessManager::setSimulateBackupRestoreFailure(bool shouldFail) {
    repository.setSimulateBackupRestoreFailure(shouldFail);
}

std::vector<MessMenuEntry> MessManager::getWeeklyMenu(const std::string& weekdayFilter) const {
    std::vector<MessMenuEntry> result;
    for (const MessMenuEntry& e : menuEntries) {
        if (!weekdayFilter.empty() && e.getWeekday() != weekdayFilter) {
            continue;
        }
        result.push_back(e);
    }
    return result;
}

std::vector<MealDeadline> MessManager::getAllDeadlines() const {
    return deadlines;
}

bool MessManager::getMenuEntry(const std::string& weekday,
                               const std::string& meal,
                               MessMenuEntry& outEntry) const {
    std::size_t idx = 0;
    if (!menuIndex.find(MessMenuEntry::makeKey(weekday, meal), idx)) {
        return false;
    }
    outEntry = menuEntries[idx];
    return true;
}

bool MessManager::getMealDeadline(const std::string& meal, MealDeadline& outDeadline) const {
    std::size_t idx = 0;
    if (!deadlineIndex.find(meal, idx)) {
        return false;
    }
    outDeadline = deadlines[idx];
    return true;
}

bool MessManager::computeCutoffAndServiceUtc(const std::string& mealDate,
                                             const std::string& meal,
                                             std::time_t& outCutoffAt,
                                             std::time_t& outServiceAt,
                                             std::string& errorMessage) const {
    errorMessage.clear();
    if (!CsvUtils::isValidDateString(mealDate)) {
        errorMessage = "Invalid meal date '" + mealDate + "' (expected YYYY-MM-DD).";
        return false;
    }
    MealDeadline dl;
    if (!getMealDeadline(meal, dl)) {
        errorMessage = "Invalid or unconfigured meal '" + meal + "'.";
        return false;
    }
    const int tzSeconds = tzOffsetMinutes * 60;
    if (!dl.computeCutoffUtc(mealDate, tzSeconds, outCutoffAt) ||
        !dl.computeServiceUtc(mealDate, tzSeconds, outServiceAt)) {
        errorMessage = "Failed to calculate cutoff/service UTC timestamps for " + mealDate + " " + meal + ".";
        return false;
    }
    return true;
}

bool MessManager::finalizeDueMealCounts(std::time_t now,
                                        const RoomManager& roomManager,
                                        const LeaveManager& leaveManager,
                                        std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!roomManager.isInitialized() || !leaveManager.isInitialized()) {
        errorMessage = "Cannot finalize meal counts: RoomManager and LeaveManager must be initialized.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid finalization timestamp.";
        return false;
    }
    if (now <= finalizedAt) {
        return true; // Watermark already covers now
    }

    const int tzSeconds = tzOffsetMinutes * 60;
    const std::string startDate = CsvUtils::formatLocalDate(finalizedAt, tzSeconds);
    // +2 days covers dayOffset = -1 (previous day) securely across midnight UTC/IST boundaries
    const std::string endDate = CsvUtils::addDaysToDate(CsvUtils::formatLocalDate(now, tzSeconds), 2);
    if (startDate.empty() || endDate.empty()) {
        errorMessage = "Failed to compute local date bounds for meal finalization.";
        return false;
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    bool changed = false;
    for (std::string d = startDate; d <= endDate; d = CsvUtils::addDaysToDate(d, 1)) {
        const std::string weekday = CsvUtils::getWeekdayName(d);
        for (const MealDeadline& dl : deadlines) {
            MessMenuEntry menuEntry;
            if (!getMenuEntry(weekday, dl.getMeal(), menuEntry) || !menuEntry.isEnabled()) {
                continue;
            }
            std::time_t cutoffAt = 0;
            std::time_t serviceAt = 0;
            if (!dl.computeCutoffUtc(d, tzSeconds, cutoffAt) ||
                !dl.computeServiceUtc(d, tzSeconds, serviceAt)) {
                continue;
            }

            // Skip slots whose cutoff was at/before initialization or already evaluated by watermark
            if (cutoffAt <= initializedAt || cutoffAt <= prevFin || cutoffAt > now) {
                continue;
            }
            const std::string key = MealCountRecord::makeKey(d, dl.getMeal());
            if (countIndex.contains(key)) {
                continue; // Immutable finalized counts never overwritten
            }

            const int demand = computeDemandAtCutoff(d, dl.getMeal(), cutoffAt, serviceAt,
                                                     roomManager, leaveManager);
            MealCountRecord rec(d, dl.getMeal(), demand, cutoffAt, now);
            if (!rec.isValid()) {
                errorMessage = "Failed to construct finalized count for " + key + ".";
                return false;
            }
            finalizedCounts.push_back(rec);
            countIndex.insert(key, finalizedCounts.size() - 1);
            changed = true;
        }
    }

    if (now > finalizedAt) {
        finalizedAt = now;
        changed = true;
    }

    if (!changed) {
        return true;
    }

    return saveStateWithRollback(prevMenu, prevDeadlines, prevPrefs, prevCounts,
                                 prevInit, prevFin, prevTz, errorMessage);
}

bool MessManager::updateMenuEntry(const std::string& wardenId,
                                  const std::string& weekday,
                                  const std::string& meal,
                                  const std::string& menuText,
                                  bool enabled,
                                  const RoomManager& roomManager,
                                  const LeaveManager& leaveManager,
                                  std::string& errorMessage,
                                  std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (now <= 0 || now < finalizedAt) {
        errorMessage = "Invalid update timestamp (cannot precede finalizedAt watermark).";
        return false;
    }

    std::size_t idx = 0;
    const std::string key = MessMenuEntry::makeKey(weekday, meal);
    if (!menuIndex.find(key, idx)) {
        errorMessage = "Invalid menu slot '" + weekday + " " + meal + "'.";
        return false;
    }

    MessMenuEntry updated(weekday, meal, menuText, enabled);
    if (!updated.isValid()) {
        errorMessage = "Invalid menu text or slot specification.";
        return false;
    }

    // Finalize all due meal counts under the PRIOR configuration before mutating menu state
    if (!finalizeDueMealCounts(now, roomManager, leaveManager, errorMessage)) {
        return false;
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    menuEntries[idx] = updated;
    return saveStateWithRollback(prevMenu, prevDeadlines, prevPrefs, prevCounts,
                                 prevInit, prevFin, prevTz, errorMessage);
}

bool MessManager::updateMealDeadline(const std::string& wardenId,
                                     const std::string& meal,
                                     const std::string& cutoffTime,
                                     int dayOffset,
                                     const std::string& serviceTime,
                                     const RoomManager& roomManager,
                                     const LeaveManager& leaveManager,
                                     std::string& errorMessage,
                                     std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (now <= 0 || now < finalizedAt) {
        errorMessage = "Invalid update timestamp (cannot precede finalizedAt watermark).";
        return false;
    }

    std::size_t idx = 0;
    if (!deadlineIndex.find(meal, idx)) {
        errorMessage = "Unknown meal type '" + meal + "'.";
        return false;
    }

    MealDeadline updated(meal, cutoffTime, dayOffset, serviceTime);
    if (!updated.isValid()) {
        errorMessage = "Invalid meal deadline config (cutoff must strictly precede serviceTime and dayOffset must be -1 or 0).";
        return false;
    }

    // Finalize due meal counts under the PRIOR deadline rules before updating deadlines
    if (!finalizeDueMealCounts(now, roomManager, leaveManager, errorMessage)) {
        return false;
    }

    // Prevent moving a deadline earlier so an unfinalized upcoming enabled meal would be skipped behind finalizedAt
    const int tzSeconds = tzOffsetMinutes * 60;
    const std::string checkStart = CsvUtils::formatLocalDate(now, tzSeconds);
    const std::string checkEnd = CsvUtils::addDaysToDate(checkStart, 2);
    for (std::string d = checkStart; d <= checkEnd; d = CsvUtils::addDaysToDate(d, 1)) {
        MessMenuEntry menuEntry;
        if (!getMenuEntry(CsvUtils::getWeekdayName(d), meal, menuEntry) || !menuEntry.isEnabled()) {
            continue;
        }
        if (countIndex.contains(MealCountRecord::makeKey(d, meal))) {
            continue; // Already finalized under prior rules -> will not skip or duplicate
        }
        std::time_t newCut = 0;
        if (updated.computeCutoffUtc(d, tzSeconds, newCut) && newCut > initializedAt && newCut <= now) {
            errorMessage = "Cannot change deadline: new cutoff is not in the future for unfinalized meal " +
                           d + " " + meal + ".";
            return false;
        }
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    deadlines[idx] = updated;
    return saveStateWithRollback(prevMenu, prevDeadlines, prevPrefs, prevCounts,
                                 prevInit, prevFin, prevTz, errorMessage);
}

bool MessManager::optOutMeal(const std::string& studentId,
                             const std::string& mealDate,
                             const std::string& meal,
                             std::string& errorMessage,
                             std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid request timestamp.";
        return false;
    }

    std::time_t cutoffAt = 0, serviceAt = 0;
    if (!computeCutoffAndServiceUtc(mealDate, meal, cutoffAt, serviceAt, errorMessage)) {
        return false;
    }

    const std::string weekday = CsvUtils::getWeekdayName(mealDate);
    MessMenuEntry menuEntry;
    if (!getMenuEntry(weekday, meal, menuEntry) || !menuEntry.isEnabled()) {
        errorMessage = meal + " on " + mealDate + " (" + weekday + ") is disabled; opt-out not applicable.";
        return false;
    }

    if (now >= cutoffAt) {
        errorMessage = "Opt-out deadline passed for " + mealDate + " " + meal +
                       " (cutoff was " + CsvUtils::formatIsoUtc(cutoffAt) + ").";
        return false;
    }

    const std::string key = MealPreference::makeKey(studentId, mealDate, meal);
    std::size_t existingIdx = 0;
    const bool found = preferenceIndex.find(key, existingIdx);
    if (found && !preferences[existingIdx].isAttending()) {
        errorMessage = "Duplicate opt-out: student '" + studentId + "' is already opted out of " +
                       mealDate + " " + meal + ".";
        return false;
    }
    if (found && now < preferences[existingIdx].getUpdatedAt()) {
        errorMessage = "Request timestamp cannot precede previous preference update time.";
        return false;
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    if (found) {
        preferences[existingIdx].updateAttending(false, now);
    } else {
        MealPreference pref(studentId, mealDate, meal, false, now);
        if (!pref.isValid()) {
            errorMessage = "Invalid meal preference details.";
            return false;
        }
        preferences.push_back(pref);
        preferenceIndex.insert(key, preferences.size() - 1);
    }

    return saveStateWithRollback(prevMenu, prevDeadlines, prevPrefs, prevCounts,
                                 prevInit, prevFin, prevTz, errorMessage);
}

bool MessManager::cancelOptOut(const std::string& studentId,
                               const std::string& mealDate,
                               const std::string& meal,
                               std::string& errorMessage,
                               std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid cancellation timestamp.";
        return false;
    }

    std::time_t cutoffAt = 0, serviceAt = 0;
    if (!computeCutoffAndServiceUtc(mealDate, meal, cutoffAt, serviceAt, errorMessage)) {
        return false;
    }
    if (now >= cutoffAt) {
        errorMessage = "Opt-out deadline passed for " + mealDate + " " + meal +
                       "; preference cannot be changed after cutoff.";
        return false;
    }

    const std::string key = MealPreference::makeKey(studentId, mealDate, meal);
    std::size_t existingIdx = 0;
    if (!preferenceIndex.find(key, existingIdx) || preferences[existingIdx].isAttending()) {
        errorMessage = "No active opt-out found for " + studentId + " on " + mealDate + " " + meal + ".";
        return false;
    }
    if (now < preferences[existingIdx].getUpdatedAt()) {
        errorMessage = "Cancellation timestamp cannot precede previous preference update time.";
        return false;
    }

    const std::vector<MessMenuEntry> prevMenu = menuEntries;
    const std::vector<MealDeadline> prevDeadlines = deadlines;
    const std::vector<MealPreference> prevPrefs = preferences;
    const std::vector<MealCountRecord> prevCounts = finalizedCounts;
    const std::time_t prevInit = initializedAt;
    const std::time_t prevFin = finalizedAt;
    const int prevTz = tzOffsetMinutes;

    preferences[existingIdx].updateAttending(true, now);
    return saveStateWithRollback(prevMenu, prevDeadlines, prevPrefs, prevCounts,
                                 prevInit, prevFin, prevTz, errorMessage);
}

bool MessManager::getStudentPreferences(const std::string& requestingStudentId,
                                        const std::string& targetStudentId,
                                        std::vector<MealPreference>& outPreferences,
                                        std::string& errorMessage) const {
    outPreferences.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students may only view their own meal preferences.";
        return false;
    }

    for (const MealPreference& p : preferences) {
        if (p.getStudentId() == targetStudentId) {
            outPreferences.push_back(p);
        }
    }
    return true;
}

bool MessManager::hasStudentOptedOut(const std::string& requestingStudentId,
                                     const std::string& targetStudentId,
                                     const std::string& mealDate,
                                     const std::string& meal,
                                     bool& outOptedOut,
                                     std::string& errorMessage) const {
    outOptedOut = false;
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students may only inspect their own meal preferences.";
        return false;
    }
    std::size_t idx = 0;
    if (preferenceIndex.find(MealPreference::makeKey(targetStudentId, mealDate, meal), idx)) {
        outOptedOut = !preferences[idx].isAttending();
    }
    return true;
}

bool MessManager::getMealDemandSummary(const std::string& mealDate,
                                       const std::string& meal,
                                       const RoomManager& roomManager,
                                       const LeaveManager& leaveManager,
                                       MealDemandSummary& outSummary,
                                       std::string& errorMessage,
                                       std::time_t now) const {
    outSummary = MealDemandSummary{};
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "MessManager is not initialized.";
        return false;
    }
    if (!roomManager.isInitialized() || !leaveManager.isInitialized()) {
        errorMessage = "RoomManager and LeaveManager must be initialized.";
        return false;
    }

    std::time_t cutoffAt = 0, serviceAt = 0;
    if (!computeCutoffAndServiceUtc(mealDate, meal, cutoffAt, serviceAt, errorMessage)) {
        return false;
    }

    const std::string weekday = CsvUtils::getWeekdayName(mealDate);
    MessMenuEntry menuEntry;
    if (!getMenuEntry(weekday, meal, menuEntry)) {
        errorMessage = "Menu slot missing for " + weekday + " " + meal + ".";
        return false;
    }

    outSummary.mealDate = mealDate;
    outSummary.meal = meal;
    outSummary.enabled = menuEntry.isEnabled();
    outSummary.cutoffAt = cutoffAt;
    outSummary.serviceAt = serviceAt;

    std::size_t countIdx = 0;
    if (countIndex.find(MealCountRecord::makeKey(mealDate, meal), countIdx)) {
        const MealCountRecord& rec = finalizedCounts[countIdx];
        outSummary.finalized = true;
        outSummary.cutoffAt = rec.getCutoffAt();
        outSummary.finalisedAt = rec.getFinalisedAt();
        outSummary.expectedCount = rec.getFinalCount();
        // Breakdown reconstructed as of rec.getCutoffAt()
        std::unordered_set<std::string> residents;
        for (const RoomAllocation& alloc : roomManager.getAllAllocations()) {
            if (alloc.getStartAt() <= rec.getCutoffAt() &&
                (alloc.getEndAt() == 0 || alloc.getEndAt() > rec.getCutoffAt())) {
                residents.insert(alloc.getStudentId());
            }
        }
        outSummary.eligibleResidents = static_cast<int>(residents.size());
        for (const std::string& sid : residents) {
            bool optedOut = false;
            std::size_t pIdx = 0;
            if (preferenceIndex.find(MealPreference::makeKey(sid, mealDate, meal), pIdx)) {
                const MealPreference& pref = preferences[pIdx];
                if (pref.getUpdatedAt() < rec.getCutoffAt() && !pref.isAttending()) {
                    optedOut = true;
                }
            }
            bool onLeave = leaveManager.hasApprovedLeaveForMeal(sid, serviceAt, rec.getCutoffAt());
            if (optedOut) ++outSummary.manualOptOuts;
            if (onLeave) ++outSummary.leaveExclusions;
            if (optedOut && onLeave) ++outSummary.bothExcluded;
            if (optedOut || onLeave) ++outSummary.totalExcluded;
        }
        return true;
    }

    if (!menuEntry.isEnabled()) {
        outSummary.expectedCount = 0;
        return true;
    }

    std::unordered_set<std::string> residents;
    const std::time_t evalAt = (now > 0) ? now : std::time(nullptr);
    for (const RoomAllocation& alloc : roomManager.getAllAllocations()) {
        if (alloc.getStartAt() <= evalAt &&
            (alloc.getEndAt() == 0 || alloc.getEndAt() > evalAt)) {
            residents.insert(alloc.getStudentId());
        }
    }
    outSummary.eligibleResidents = static_cast<int>(residents.size());
    for (const std::string& sid : residents) {
        bool optedOut = false;
        std::size_t pIdx = 0;
        if (preferenceIndex.find(MealPreference::makeKey(sid, mealDate, meal), pIdx)) {
            if (!preferences[pIdx].isAttending()) {
                optedOut = true;
            }
        }
        bool onLeave = leaveManager.hasApprovedLeaveForMeal(sid, serviceAt, 0);
        if (optedOut) ++outSummary.manualOptOuts;
        if (onLeave) ++outSummary.leaveExclusions;
        if (optedOut && onLeave) ++outSummary.bothExcluded;
        if (optedOut || onLeave) ++outSummary.totalExcluded;
    }
    outSummary.expectedCount = std::max(0, outSummary.eligibleResidents - outSummary.totalExcluded);
    return true;
}

std::vector<MealCountRecord> MessManager::getFinalizedCounts(const std::string& fromDate,
                                                           const std::string& toDate,
                                                           const std::string& mealFilter) const {
    std::vector<MealCountRecord> result;
    for (const MealCountRecord& rec : finalizedCounts) {
        if (!fromDate.empty() && rec.getMealDate() < fromDate) continue;
        if (!toDate.empty() && rec.getMealDate() > toDate) continue;
        if (!mealFilter.empty() && rec.getMeal() != mealFilter) continue;
        result.push_back(rec);
    }
    return result;
}

std::string MessManager::exportFinalizedCountsReportCsv(const std::string& fromDate,
                                                        const std::string& toDate,
                                                        const std::string& mealFilter) const {
    std::string out = CsvUtils::serializeExportRow(
        {"mealDate", "meal", "finalCount", "cutoffAt", "finalisedAt"});
    for (const MealCountRecord& rec : getFinalizedCounts(fromDate, toDate, mealFilter)) {
        out += CsvUtils::serializeExportRow({
            rec.getMealDate(),
            rec.getMeal(),
            std::to_string(rec.getFinalCount()),
            CsvUtils::formatIsoUtc(rec.getCutoffAt()),
            CsvUtils::formatIsoUtc(rec.getFinalisedAt())
        });
    }
    return out;
}

std::vector<std::string> MessManager::getReferencedStudentIds() const {
    std::unordered_set<std::string> seen;
    std::vector<std::string> result;
    for (const MealPreference& pref : preferences) {
        if (seen.insert(pref.getStudentId()).second) {
            result.push_back(pref.getStudentId());
        }
    }
    return result;
}
