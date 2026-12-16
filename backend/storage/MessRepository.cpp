#include "storage/MessRepository.h"
#include "storage/CsvUtils.h"

#include <cctype>
#include <filesystem>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> MENU_HEADER = {"weekday", "meal", "menuText", "enabled"};
const std::vector<std::string> DEADLINES_HEADER = {"meal", "cutoffTime", "dayOffset", "serviceTime"};
const std::vector<std::string> PREFERENCES_HEADER = {"studentId", "mealDate", "meal", "attending", "updatedAt"};
const std::vector<std::string> COUNTS_HEADER = {"mealDate", "meal", "finalCount", "cutoffAt", "finalisedAt"};

const std::vector<std::string> MESS_OWNED_SETTING_KEYS = {
    "messInitializedAt", "messFinalizedAt", "messTimezoneOffsetMinutes"
};

bool isMessOwnedSettingKey(const std::string& key) {
    for (const auto& k : MESS_OWNED_SETTING_KEYS) {
        if (k == key) return true;
    }
    return false;
}

bool parseBoolFlag(const std::string& s, bool& outVal) {
    if (s == "1" || s == "true") {
        outVal = true;
        return true;
    }
    if (s == "0" || s == "false") {
        outVal = false;
        return true;
    }
    return false;
}

bool parseSignedInt(const std::string& s, int& outVal) {
    if (s.empty()) return false;
    std::size_t idx = 0;
    bool negative = false;
    if (s[0] == '-') {
        negative = true;
        idx = 1;
    } else if (s[0] == '+') {
        idx = 1;
    }
    if (idx >= s.size()) return false;
    long long val = 0;
    for (; idx < s.size(); ++idx) {
        unsigned char ch = static_cast<unsigned char>(s[idx]);
        if (!std::isdigit(ch)) return false;
        val = val * 10 + (ch - '0');
        if (val > 1000000000LL) return false;
    }
    outVal = static_cast<int>(negative ? -val : val);
    return true;
}

bool csvHasDataRows(const std::string& path,
                    const std::vector<std::string>& expectedHeader,
                    bool& outHasRows,
                    std::string& errorMessage) {
    outHasRows = false;
    std::string text;
    bool exists = false;
    if (!CsvUtils::readFile(path, text, exists, errorMessage)) {
        return false;
    }
    if (!exists) return true;
    if (text.empty()) {
        errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
        return false;
    }
    std::vector<std::vector<std::string>> rows;
    if (!CsvUtils::parseContent(text, rows, errorMessage)) {
        errorMessage = "In '" + path + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != expectedHeader) {
        errorMessage = "Invalid CSV header in '" + path + "'.";
        return false;
    }
    outHasRows = rows.size() > 1;
    return true;
}

} // namespace

MessRepository::MessRepository(const std::string& dataDir)
    : dataDir(dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string MessRepository::menuPath() const { return dataDir + "/mess_menu.csv"; }
std::string MessRepository::deadlinesPath() const { return dataDir + "/meal_deadlines.csv"; }
std::string MessRepository::preferencesPath() const { return dataDir + "/meal_preferences.csv"; }
std::string MessRepository::countsPath() const { return dataDir + "/meal_counts.csv"; }
std::string MessRepository::settingsPath() const { return dataDir + "/settings.csv"; }
std::string MessRepository::journalPath() const { return dataDir + "/.mess_commit_journal"; }

void MessRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void MessRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void MessRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::vector<MessMenuEntry> MessRepository::createDefaultMenu() {
    std::vector<MessMenuEntry> entries;
    entries.reserve(21);
    for (const std::string& day : MessMenuEntry::validWeekdays()) {
        for (const std::string& meal : MessMenuEntry::validMeals()) {
            entries.emplace_back(day, meal, "Menu not configured", true);
        }
    }
    return entries;
}

std::vector<MealDeadline> MessRepository::createDefaultDeadlines() {
    return {
        MealDeadline("Breakfast", "22:00", -1, "07:30"),
        MealDeadline("Lunch", "09:00", 0, "12:30"),
        MealDeadline("Dinner", "16:00", 0, "19:30")
    };
}

std::string MessRepository::serializeMenu(const std::vector<MessMenuEntry>& menu) {
    std::string out = CsvUtils::serializeRow(MENU_HEADER);
    for (const MessMenuEntry& e : menu) {
        out += CsvUtils::serializeRow({
            e.getWeekday(),
            e.getMeal(),
            e.getMenuText(),
            e.isEnabled() ? "1" : "0"
        });
    }
    return out;
}

std::string MessRepository::serializeDeadlines(const std::vector<MealDeadline>& deadlines) {
    std::string out = CsvUtils::serializeRow(DEADLINES_HEADER);
    for (const MealDeadline& d : deadlines) {
        out += CsvUtils::serializeRow({
            d.getMeal(),
            d.getCutoffTime(),
            std::to_string(d.getDayOffset()),
            d.getServiceTime()
        });
    }
    return out;
}

std::string MessRepository::serializePreferences(const std::vector<MealPreference>& preferences) {
    std::string out = CsvUtils::serializeRow(PREFERENCES_HEADER);
    for (const MealPreference& p : preferences) {
        out += CsvUtils::serializeRow({
            p.getStudentId(),
            p.getMealDate(),
            p.getMeal(),
            p.isAttending() ? "1" : "0",
            CsvUtils::formatIsoUtc(p.getUpdatedAt())
        });
    }
    return out;
}

std::string MessRepository::serializeCounts(const std::vector<MealCountRecord>& counts) {
    std::string out = CsvUtils::serializeRow(COUNTS_HEADER);
    for (const MealCountRecord& c : counts) {
        out += CsvUtils::serializeRow({
            c.getMealDate(),
            c.getMeal(),
            std::to_string(c.getFinalCount()),
            CsvUtils::formatIsoUtc(c.getCutoffAt()),
            CsvUtils::formatIsoUtc(c.getFinalisedAt())
        });
    }
    return out;
}

std::string MessRepository::serializeSettings(
    std::time_t initializedAt,
    std::time_t finalizedAt,
    int tzOffsetMinutes,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow({"key", "value"});
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    out += CsvUtils::serializeRow({"messInitializedAt", CsvUtils::formatIsoUtc(initializedAt)});
    out += CsvUtils::serializeRow({"messFinalizedAt", CsvUtils::formatIsoUtc(finalizedAt)});
    out += CsvUtils::serializeRow({"messTimezoneOffsetMinutes", std::to_string(tzOffsetMinutes)});
    return out;
}

bool MessRepository::readExtraSettingsFromDisk(
    std::vector<std::pair<std::string, std::string>>& outExtra,
    std::string& errorMessage) const {
    outExtra.clear();
    std::error_code ec;
    if (!fs::exists(settingsPath(), ec)) {
        return true;
    }
    std::vector<std::pair<std::string, std::string>> allPairs;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allPairs, errorMessage)) {
        return false;
    }
    for (const auto& kv : allPairs) {
        if (!isMessOwnedSettingKey(kv.first)) {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool MessRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> permittedTargets = {
        menuPath(), deadlinesPath(), preferencesPath(), countsPath(), settingsPath()
    };
    return CsvUtils::recoverTransactionJournal(
        journalPath(),
        settingsPath(),
        permittedTargets,
        MESS_OWNED_SETTING_KEYS,
        settingsPath() + ".mess.bak",
        simulateBackupRestoreFailureFlag,
        errorMessage);
}

bool MessRepository::initializeMissingFiles(std::time_t initNow, std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasMenu = fs::exists(menuPath(), ec);
    const bool hasDeadlines = fs::exists(deadlinesPath(), ec);
    const bool hasPrefs = fs::exists(preferencesPath(), ec);
    const bool hasCounts = fs::exists(countsPath(), ec);
    const bool hasSettings = fs::exists(settingsPath(), ec);

    // Consistency checks: reject missing config if preferences or finalized counts exist
    if (!hasDeadlines && (hasPrefs || hasCounts)) {
        bool prefsRows = false, countsRows = false;
        if (hasPrefs && !csvHasDataRows(preferencesPath(), PREFERENCES_HEADER, prefsRows, errorMessage)) {
            return false;
        }
        if (hasCounts && !csvHasDataRows(countsPath(), COUNTS_HEADER, countsRows, errorMessage)) {
            return false;
        }
        if (prefsRows || countsRows) {
            errorMessage = "Inconsistency error: mess records exist, but '" +
                           deadlinesPath() + "' is missing.";
            return false;
        }
    }
    if (!hasMenu && (hasPrefs || hasCounts)) {
        bool prefsRows = false, countsRows = false;
        if (hasPrefs && !csvHasDataRows(preferencesPath(), PREFERENCES_HEADER, prefsRows, errorMessage)) {
            return false;
        }
        if (hasCounts && !csvHasDataRows(countsPath(), COUNTS_HEADER, countsRows, errorMessage)) {
            return false;
        }
        if (prefsRows || countsRows) {
            errorMessage = "Inconsistency error: mess records exist, but '" +
                           menuPath() + "' is missing.";
            return false;
        }
    }

    if (!hasMenu && !CsvUtils::writeFileSafely(menuPath(), serializeMenu(createDefaultMenu()), errorMessage)) {
        return false;
    }
    if (!hasDeadlines && !CsvUtils::writeFileSafely(deadlinesPath(), serializeDeadlines(createDefaultDeadlines()), errorMessage)) {
        return false;
    }
    if (!hasPrefs && !CsvUtils::writeFileSafely(preferencesPath(), CsvUtils::serializeRow(PREFERENCES_HEADER), errorMessage)) {
        return false;
    }
    if (!hasCounts && !CsvUtils::writeFileSafely(countsPath(), CsvUtils::serializeRow(COUNTS_HEADER), errorMessage)) {
        return false;
    }

    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".mess_commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize settings.csv while another transaction journal is unresolved: " +
                           otherJournal;
            return false;
        }
        std::time_t seedNow = (initNow > 0) ? initNow : std::time(nullptr);
        if (!CsvUtils::writeFileSafely(settingsPath(),
                                       serializeSettings(seedNow, seedNow, DEFAULT_TZ_OFFSET_MINUTES, {}),
                                       errorMessage)) {
            return false;
        }
    }
    return true;
}

bool MessRepository::loadAll(std::vector<MessMenuEntry>& outMenu,
                             std::vector<MealDeadline>& outDeadlines,
                             std::vector<MealPreference>& outPreferences,
                             std::vector<MealCountRecord>& outCounts,
                             std::time_t& outInitializedAt,
                             std::time_t& outFinalizedAt,
                             int& outTzOffsetMinutes,
                             std::string& errorMessage,
                             std::time_t defaultInitNow,
                             bool* outNeedsPersistInit) const {
    if (outNeedsPersistInit != nullptr) {
        *outNeedsPersistInit = false;
    }
    errorMessage.clear();
    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }
    if (!initializeMissingFiles(defaultInitNow, errorMessage)) {
        return false;
    }

    auto readAndParse = [&](const std::string& path,
                            const std::vector<std::string>& expectedHeader,
                            std::vector<std::vector<std::string>>& outRows) -> bool {
        std::string text;
        bool exists = false;
        if (!CsvUtils::readFile(path, text, exists, errorMessage)) {
            return false;
        }
        if (!exists || text.empty()) {
            errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
            return false;
        }
        if (!CsvUtils::parseContent(text, outRows, errorMessage)) {
            errorMessage = "In '" + path + "': " + errorMessage;
            return false;
        }
        if (outRows.empty() || outRows[0] != expectedHeader) {
            errorMessage = "Invalid CSV header in '" + path + "'.";
            return false;
        }
        return true;
    };

    // 1. mess_menu.csv (all 21 weekday x meal slots expected without duplicates)
    std::vector<std::vector<std::string>> menuRows;
    if (!readAndParse(menuPath(), MENU_HEADER, menuRows)) return false;

    std::vector<MessMenuEntry> tempMenu;
    std::unordered_set<std::string> seenMenuKeys;
    for (std::size_t r = 1; r < menuRows.size(); ++r) {
        const auto& row = menuRows[r];
        if (row.size() != MENU_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + menuPath() + "'.";
            return false;
        }
        bool enabled = false;
        if (!parseBoolFlag(row[3], enabled)) {
            errorMessage = "Invalid enabled flag on row " + std::to_string(r + 1) + " in '" + menuPath() + "'.";
            return false;
        }
        MessMenuEntry entry(row[0], row[1], row[2], enabled);
        if (!entry.isValid()) {
            errorMessage = "Invalid menu entry on row " + std::to_string(r + 1) + " in '" + menuPath() + "'.";
            return false;
        }
        if (seenMenuKeys.count(entry.getKey()) > 0) {
            errorMessage = "Duplicate menu slot '" + entry.getKey() + "' in '" + menuPath() + "'.";
            return false;
        }
        seenMenuKeys.insert(entry.getKey());
        tempMenu.push_back(entry);
    }
    if (tempMenu.size() != 21) {
        errorMessage = "Incomplete menu configuration in '" + menuPath() +
                       "': expected all 21 weekly meal slots.";
        return false;
    }

    // 2. meal_deadlines.csv (all 3 meals expected without duplicates)
    std::vector<std::vector<std::string>> deadlineRows;
    if (!readAndParse(deadlinesPath(), DEADLINES_HEADER, deadlineRows)) return false;

    std::vector<MealDeadline> tempDeadlines;
    std::unordered_set<std::string> seenDeadlineMeals;
    for (std::size_t r = 1; r < deadlineRows.size(); ++r) {
        const auto& row = deadlineRows[r];
        if (row.size() != DEADLINES_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + deadlinesPath() + "'.";
            return false;
        }
        int dayOff = 0;
        if (!parseSignedInt(row[2], dayOff)) {
            errorMessage = "Invalid dayOffset on row " + std::to_string(r + 1) + " in '" + deadlinesPath() + "'.";
            return false;
        }
        MealDeadline dl(row[0], row[1], dayOff, row[3]);
        if (!dl.isValid()) {
            errorMessage = "Invalid deadline config on row " + std::to_string(r + 1) + " in '" + deadlinesPath() + "'.";
            return false;
        }
        if (seenDeadlineMeals.count(dl.getMeal()) > 0) {
            errorMessage = "Duplicate deadline for meal '" + dl.getMeal() + "' in '" + deadlinesPath() + "'.";
            return false;
        }
        seenDeadlineMeals.insert(dl.getMeal());
        tempDeadlines.push_back(dl);
    }
    if (tempDeadlines.size() != 3) {
        errorMessage = "Incomplete deadlines configuration in '" + deadlinesPath() +
                       "': expected Breakfast, Lunch, and Dinner.";
        return false;
    }

    // 3. meal_preferences.csv
    std::vector<std::vector<std::string>> prefRows;
    if (!readAndParse(preferencesPath(), PREFERENCES_HEADER, prefRows)) return false;

    std::vector<MealPreference> tempPrefs;
    std::unordered_set<std::string> seenPrefKeys;
    for (std::size_t r = 1; r < prefRows.size(); ++r) {
        const auto& row = prefRows[r];
        if (row.size() != PREFERENCES_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + preferencesPath() + "'.";
            return false;
        }
        bool attending = false;
        std::time_t updAt = 0;
        if (!parseBoolFlag(row[3], attending) || !CsvUtils::parseIsoUtc(row[4], updAt)) {
            errorMessage = "Invalid preference field on row " + std::to_string(r + 1) + " in '" + preferencesPath() + "'.";
            return false;
        }
        MealPreference pref(row[0], row[1], row[2], attending, updAt);
        if (!pref.isValid()) {
            errorMessage = "Invalid meal preference on row " + std::to_string(r + 1) + " in '" + preferencesPath() + "'.";
            return false;
        }
        if (seenPrefKeys.count(pref.getKey()) > 0) {
            errorMessage = "Duplicate preference key '" + pref.getKey() + "' in '" + preferencesPath() + "'.";
            return false;
        }
        seenPrefKeys.insert(pref.getKey());
        tempPrefs.push_back(pref);
    }

    // 4. meal_counts.csv
    std::vector<std::vector<std::string>> countRows;
    if (!readAndParse(countsPath(), COUNTS_HEADER, countRows)) return false;

    std::vector<MealCountRecord> tempCounts;
    std::unordered_set<std::string> seenCountKeys;
    for (std::size_t r = 1; r < countRows.size(); ++r) {
        const auto& row = countRows[r];
        if (row.size() != COUNTS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + countsPath() + "'.";
            return false;
        }
        int finalCount = 0;
        std::time_t cutoffAt = 0, finAt = 0;
        if (!parseSignedInt(row[2], finalCount) ||
            !CsvUtils::parseIsoUtc(row[3], cutoffAt) ||
            !CsvUtils::parseIsoUtc(row[4], finAt)) {
            errorMessage = "Invalid meal count field on row " + std::to_string(r + 1) + " in '" + countsPath() + "'.";
            return false;
        }
        MealCountRecord rec(row[0], row[1], finalCount, cutoffAt, finAt);
        if (!rec.isValid()) {
            errorMessage = "Invalid meal count record on row " + std::to_string(r + 1) + " in '" + countsPath() + "'.";
            return false;
        }
        if (seenCountKeys.count(rec.getKey()) > 0) {
            errorMessage = "Duplicate finalized count '" + rec.getKey() + "' in '" + countsPath() + "'.";
            return false;
        }
        seenCountKeys.insert(rec.getKey());
        tempCounts.push_back(rec);
    }

    // 5. settings.csv (preserve other module keys; default messInitializedAt if absent in shared settings)
    std::vector<std::pair<std::string, std::string>> allSettings;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allSettings, errorMessage)) {
        return false;
    }

    std::time_t initAt = 0;
    std::time_t finAt = 0;
    int tzMins = DEFAULT_TZ_OFFSET_MINUTES;
    bool hasInitAt = false;
    bool hasFinAt = false;
    std::vector<std::pair<std::string, std::string>> extraSettings;

    for (const auto& kv : allSettings) {
        if (kv.first == "messInitializedAt") {
            if (!CsvUtils::parseIsoUtc(kv.second, initAt)) {
                errorMessage = "Invalid messInitializedAt in '" + settingsPath() + "'.";
                return false;
            }
            hasInitAt = true;
        } else if (kv.first == "messFinalizedAt") {
            if (!CsvUtils::parseIsoUtc(kv.second, finAt)) {
                errorMessage = "Invalid messFinalizedAt in '" + settingsPath() + "'.";
                return false;
            }
            hasFinAt = true;
        } else if (kv.first == "messTimezoneOffsetMinutes") {
            if (!parseSignedInt(kv.second, tzMins) || tzMins < -720 || tzMins > 840) {
                errorMessage = "Invalid messTimezoneOffsetMinutes in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    std::time_t fallbackNow = (defaultInitNow > 0) ? defaultInitNow : std::time(nullptr);
    if (!hasInitAt) {
        initAt = fallbackNow;
    }
    if (!hasFinAt) {
        finAt = initAt;
    }
    if (outNeedsPersistInit != nullptr && (!hasInitAt || !hasFinAt)) {
        *outNeedsPersistInit = true;
    }
    if (finAt < initAt) {
        errorMessage = "Inconsistency error in '" + settingsPath() +
                       "': messFinalizedAt precedes messInitializedAt.";
        return false;
    }

    cachedExtraSettings = extraSettings;
    outMenu.swap(tempMenu);
    outDeadlines.swap(tempDeadlines);
    outPreferences.swap(tempPrefs);
    outCounts.swap(tempCounts);
    outInitializedAt = initAt;
    outFinalizedAt = finAt;
    outTzOffsetMinutes = tzMins;
    return true;
}

bool MessRepository::saveAll(const std::vector<MessMenuEntry>& menu,
                             const std::vector<MealDeadline>& deadlines,
                             const std::vector<MealPreference>& preferences,
                             const std::vector<MealCountRecord>& counts,
                             std::time_t initializedAt,
                             std::time_t finalizedAt,
                             int tzOffsetMinutes,
                             std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }

    std::string otherJournal;
    if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".mess_commit_journal", otherJournal, errorMessage)) {
        return false;
    }
    if (!otherJournal.empty()) {
        errorMessage = "Cannot modify shared settings while another transaction journal is unresolved: " +
                       otherJournal;
        return false;
    }

    std::vector<std::pair<std::string, std::string>> extraSettings = cachedExtraSettings;
    if (fs::exists(settingsPath(), ec)) {
        std::vector<std::pair<std::string, std::string>> diskExtra;
        if (!readExtraSettingsFromDisk(diskExtra, errorMessage)) {
            return false;
        }
        extraSettings = diskExtra;
        cachedExtraSettings = diskExtra;
    }

    const std::vector<CsvUtils::StagedFileSpec> files = {
        {menuPath(), menuPath() + ".tmp", menuPath() + ".bak", serializeMenu(menu)},
        {deadlinesPath(), deadlinesPath() + ".tmp", deadlinesPath() + ".bak", serializeDeadlines(deadlines)},
        {preferencesPath(), preferencesPath() + ".tmp", preferencesPath() + ".bak", serializePreferences(preferences)},
        {countsPath(), countsPath() + ".tmp", countsPath() + ".bak", serializeCounts(counts)},
        {settingsPath(), settingsPath() + ".mess.tmp", settingsPath() + ".mess.bak",
         serializeSettings(initializedAt, finalizedAt, tzOffsetMinutes, extraSettings)}
    };

    return CsvUtils::executeStagedCommit(
        dataDir,
        ".mess_commit_journal",
        settingsPath(),
        files,
        MESS_OWNED_SETTING_KEYS,
        simulateWriteFailureFlag,
        simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag,
        errorMessage);
}
