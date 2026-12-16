#include "storage/ComplaintRepository.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> COMPLAINTS_HEADER = {
    "complaintId", "studentId", "roomNumber", "category", "issue", "description",
    "priority", "status", "safetyHazard", "needsWardenReview",
    "createdAt", "deadlineAt", "startedAt", "resolvedAt", "updatedAt", "resolutionNotes"
};

const std::vector<std::string> HISTORY_HEADER = {
    "eventId", "complaintId", "actorId", "eventType",
    "oldValue", "newValue", "reason", "createdAt"
};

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

bool parsePositiveInt(const std::string& s, int& outVal) {
    if (s.empty()) {
        return false;
    }
    long long val = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
        val = val * 10 + (ch - '0');
        if (val > 1000000000LL) {
            return false;
        }
    }
    if (val <= 0) {
        return false;
    }
    outVal = static_cast<int>(val);
    return true;
}

int extractIdSuffix(const std::string& id, const std::string& prefix) {
    if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
        return 0;
    }
    int num = 0;
    if (!parsePositiveInt(id.substr(prefix.size()), num)) {
        return 0;
    }
    return num;
}

// Checks whether an existing CSV file contains at least one data row beyond the header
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
    if (!exists) {
        return true;
    }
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
        errorMessage = "Invalid or missing header in '" + path + "'.";
        return false;
    }
    outHasRows = (rows.size() > 1);
    return true;
}

} // namespace

ComplaintRepository::ComplaintRepository(const std::string& dataDir)
    : dataDir(dataDir.empty() ? "data" : dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string ComplaintRepository::complaintsPath() const {
    return dataDir + "/complaints.csv";
}

std::string ComplaintRepository::historyPath() const {
    return dataDir + "/complaint_history.csv";
}

std::string ComplaintRepository::settingsPath() const {
    return dataDir + "/settings.csv";
}

std::string ComplaintRepository::journalPath() const {
    return dataDir + "/.commit_journal";
}

void ComplaintRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void ComplaintRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void ComplaintRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::string ComplaintRepository::serializeComplaints(const std::vector<Complaint>& complaints) {
    std::string out = CsvUtils::serializeRow(COMPLAINTS_HEADER);
    for (const Complaint& c : complaints) {
        std::vector<std::string> row = {
            c.getComplaintId(),
            c.getStudentId(),
            c.getRoomNumber(),
            c.getCategory(),
            c.getIssue(),
            c.getDescription(),
            c.getPriority(),
            c.getStatus(),
            c.isSafetyHazard() ? "1" : "0",
            c.getNeedsWardenReview() ? "1" : "0",
            CsvUtils::formatIsoUtc(c.getCreatedAt()),
            CsvUtils::formatIsoUtc(c.getDeadlineAt()),
            CsvUtils::formatIsoUtc(c.getStartedAt()),
            CsvUtils::formatIsoUtc(c.getResolvedAt()),
            CsvUtils::formatIsoUtc(c.getUpdatedAt()),
            c.getResolutionNotes()
        };
        out += CsvUtils::serializeRow(row);
    }
    return out;
}

std::string ComplaintRepository::serializeHistory(const std::vector<ComplaintEvent>& events) {
    std::string out = CsvUtils::serializeRow(HISTORY_HEADER);
    for (const ComplaintEvent& ev : events) {
        std::vector<std::string> row = {
            ev.eventId,
            ev.complaintId,
            ev.actorId,
            ev.eventType,
            ev.oldValue,
            ev.newValue,
            ev.reason,
            CsvUtils::formatIsoUtc(ev.createdAt)
        };
        out += CsvUtils::serializeRow(row);
    }
    return out;
}

std::string ComplaintRepository::serializeSettings(
    int nextComplaintNum,
    int nextEventNum,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow({"key", "value"});
    out += CsvUtils::serializeRow({"nextComplaintNum", std::to_string(nextComplaintNum)});
    out += CsvUtils::serializeRow({"nextEventNum", std::to_string(nextEventNum)});
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    return out;
}

bool ComplaintRepository::readExtraSettingsFromDisk(
    std::vector<std::pair<std::string, std::string>>& outExtra,
    std::string& errorMessage) const {
    outExtra.clear();
    std::error_code ec;
    if (!fs::exists(settingsPath(), ec)) {
        return true;
    }
    std::vector<std::pair<std::string, std::string>> pairs;
    if (!CsvUtils::parseSettingsFile(settingsPath(), pairs, errorMessage)) {
        return false;
    }
    for (const auto& kv : pairs) {
        if (kv.first != "nextComplaintNum" && kv.first != "nextEventNum") {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool ComplaintRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> allowed = {complaintsPath(), historyPath(), settingsPath()};
    const std::vector<std::string> owned = {"nextComplaintNum", "nextEventNum"};
    return CsvUtils::recoverTransactionJournal(
        journalPath(), settingsPath(), allowed, owned,
        settingsPath() + ".complaint.bak", simulateBackupRestoreFailureFlag, errorMessage);
}

bool ComplaintRepository::initializeMissingFiles(std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasComplaints = fs::exists(complaintsPath(), ec);
    const bool hasHistory = fs::exists(historyPath(), ec);
    const bool hasSettings = fs::exists(settingsPath(), ec);

    // Guard against silent recreation of missing history when complaints already exist
    if (hasComplaints && !hasHistory) {
        bool complaintsHaveRows = false;
        if (!csvHasDataRows(complaintsPath(), COMPLAINTS_HEADER, complaintsHaveRows, errorMessage)) {
            errorMessage = "Missing '" + historyPath() + "' and '" + complaintsPath() +
                           "' could not be verified: " + errorMessage;
            return false;
        }
        if (complaintsHaveRows) {
            errorMessage = "Inconsistency error: '" + complaintsPath() +
                           "' contains existing complaint records, but '" + historyPath() +
                           "' is missing. Refusing to silently recreate an empty history file.";
            return false;
        }
    }

    // Guard against silent recreation of missing complaints when history already exists
    if (!hasComplaints && hasHistory) {
        bool historyHasRows = false;
        if (!csvHasDataRows(historyPath(), HISTORY_HEADER, historyHasRows, errorMessage)) {
            errorMessage = "Missing '" + complaintsPath() + "' and '" + historyPath() +
                           "' could not be verified: " + errorMessage;
            return false;
        }
        if (historyHasRows) {
            errorMessage = "Inconsistency error: '" + historyPath() +
                           "' contains existing history events, but '" + complaintsPath() +
                           "' is missing. Refusing to silently recreate an empty complaints file.";
            return false;
        }
    }

    if (!hasComplaints) {
        if (!CsvUtils::writeFileSafely(complaintsPath(),
                                       CsvUtils::serializeRow(COMPLAINTS_HEADER),
                                       errorMessage)) {
            return false;
        }
    }

    if (!hasHistory) {
        if (!CsvUtils::writeFileSafely(historyPath(),
                                       CsvUtils::serializeRow(HISTORY_HEADER),
                                       errorMessage)) {
            return false;
        }
    }

    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize shared settings.csv while another journal is unresolved: " +
                           otherJournal;
            return false;
        }
        if (!CsvUtils::writeFileSafely(settingsPath(),
                                       serializeSettings(1001, 1001, {}),
                                       errorMessage)) {
            return false;
        }
    }

    return true;
}

bool ComplaintRepository::loadAll(std::vector<Complaint>& outComplaints,
                                  std::vector<ComplaintEvent>& outEvents,
                                  int& outNextComplaintNum,
                                  int& outNextEventNum,
                                  std::string& errorMessage) const {
    std::vector<Complaint> tempComplaints;
    std::vector<ComplaintEvent> tempEvents;
    int tempNextComplaintNum = 1001;
    int tempNextEventNum = 1001;
    errorMessage.clear();

    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }

    if (!initializeMissingFiles(errorMessage)) {
        return false;
    }

    // 1. Read & parse complaints.csv
    std::string complaintsText;
    bool exists = false;
    if (!CsvUtils::readFile(complaintsPath(), complaintsText, exists, errorMessage)) {
        return false;
    }
    if (complaintsText.empty()) {
        errorMessage = "Malformed CSV: '" + complaintsPath() + "' is empty (missing header).";
        return false;
    }

    std::vector<std::vector<std::string>> complaintRows;
    if (!CsvUtils::parseContent(complaintsText, complaintRows, errorMessage)) {
        errorMessage = "In '" + complaintsPath() + "': " + errorMessage;
        return false;
    }
    if (complaintRows.empty() || complaintRows[0] != COMPLAINTS_HEADER) {
        errorMessage = "Invalid or missing header in '" + complaintsPath() + "'.";
        return false;
    }

    std::unordered_set<std::string> seenComplaintIds;
    std::unordered_map<std::string, std::size_t> complaintIndexById;
    int maxComplaintNum = 1000;

    for (std::size_t r = 1; r < complaintRows.size(); ++r) {
        const auto& row = complaintRows[r];
        if (row.size() != COMPLAINTS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + complaintsPath() +
                           "': expected " + std::to_string(COMPLAINTS_HEADER.size()) +
                           " columns, got " + std::to_string(row.size()) + ".";
            return false;
        }

        const std::string& cmpId = row[0];
        if (seenComplaintIds.count(cmpId) > 0) {
            errorMessage = "Duplicate complaint ID '" + cmpId + "' found in '" + complaintsPath() + "'.";
            return false;
        }

        bool isHazard = false, needsReview = false;
        if (!parseBoolFlag(row[8], isHazard) || !parseBoolFlag(row[9], needsReview)) {
            errorMessage = "Invalid boolean flag at row " + std::to_string(r + 1) + " in '" + complaintsPath() + "'.";
            return false;
        }

        std::time_t createdAt = 0, deadlineAt = 0, startedAt = 0, resolvedAt = 0, updatedAt = 0;
        if (!CsvUtils::parseIsoUtc(row[10], createdAt) ||
            !CsvUtils::parseIsoUtc(row[11], deadlineAt) ||
            !CsvUtils::parseIsoUtc(row[14], updatedAt)) {
            errorMessage = "Invalid required timestamp at row " + std::to_string(r + 1) + " in '" + complaintsPath() + "'.";
            return false;
        }
        if (!row[12].empty() && !CsvUtils::parseIsoUtc(row[12], startedAt)) {
            errorMessage = "Invalid startedAt timestamp at row " + std::to_string(r + 1) + " in '" + complaintsPath() + "'.";
            return false;
        }
        if (!row[13].empty() && !CsvUtils::parseIsoUtc(row[13], resolvedAt)) {
            errorMessage = "Invalid resolvedAt timestamp at row " + std::to_string(r + 1) + " in '" + complaintsPath() + "'.";
            return false;
        }

        Complaint restored = Complaint::restoreFromRecord(
            cmpId, row[1], row[2], row[3], row[4], row[5],
            row[6], row[7], isHazard, needsReview,
            createdAt, deadlineAt, startedAt, resolvedAt, updatedAt, row[15]);

        if (!restored.isValid()) {
            errorMessage = "Invalid complaint record '" + cmpId + "' at row " +
                           std::to_string(r + 1) + " in '" + complaintsPath() + "'.";
            return false;
        }

        seenComplaintIds.insert(cmpId);
        complaintIndexById[cmpId] = tempComplaints.size();
        int suffix = extractIdSuffix(cmpId, "CMP-");
        if (suffix > maxComplaintNum) {
            maxComplaintNum = suffix;
        }
        tempComplaints.push_back(restored);
    }

    // 2. Read & parse complaint_history.csv
    std::string historyText;
    if (!CsvUtils::readFile(historyPath(), historyText, exists, errorMessage)) {
        return false;
    }
    if (historyText.empty()) {
        errorMessage = "Malformed CSV: '" + historyPath() + "' is empty (missing header).";
        return false;
    }

    std::vector<std::vector<std::string>> historyRows;
    if (!CsvUtils::parseContent(historyText, historyRows, errorMessage)) {
        errorMessage = "In '" + historyPath() + "': " + errorMessage;
        return false;
    }
    if (historyRows.empty() || historyRows[0] != HISTORY_HEADER) {
        errorMessage = "Invalid or missing header in '" + historyPath() + "'.";
        return false;
    }

    std::unordered_set<std::string> seenEventIds;
    int maxEventNum = 1000;

    for (std::size_t r = 1; r < historyRows.size(); ++r) {
        const auto& row = historyRows[r];
        if (row.size() != HISTORY_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + historyPath() +
                           "': expected " + std::to_string(HISTORY_HEADER.size()) +
                           " columns, got " + std::to_string(row.size()) + ".";
            return false;
        }

        if (seenEventIds.count(row[0]) > 0) {
            errorMessage = "Duplicate event ID '" + row[0] + "' in '" + historyPath() + "'.";
            return false;
        }

        std::time_t evTime = 0;
        if (!CsvUtils::parseIsoUtc(row[7], evTime)) {
            errorMessage = "Invalid timestamp at row " + std::to_string(r + 1) + " in '" + historyPath() + "'.";
            return false;
        }

        ComplaintEvent ev{row[0], row[1], row[2], row[3], row[4], row[5], row[6], evTime};
        if (!ev.isValid()) {
            errorMessage = "Invalid history event at row " + std::to_string(r + 1) + " in '" + historyPath() + "'.";
            return false;
        }

        if (seenComplaintIds.count(ev.complaintId) == 0) {
            errorMessage = "Consistency error in '" + historyPath() + "': event '" + ev.eventId +
                           "' references missing complaint '" + ev.complaintId + "'.";
            return false;
        }

        seenEventIds.insert(ev.eventId);
        if (ev.eventType == "PRIORITY_OVERRIDE") {
            auto it = complaintIndexById.find(ev.complaintId);
            if (it != complaintIndexById.end()) {
                tempComplaints[it->second].restorePriorityChangeReason(ev.reason);
            }
        }
        int suffix = extractIdSuffix(ev.eventId, "EVT-");
        if (suffix > maxEventNum) {
            maxEventNum = suffix;
        }
        tempEvents.push_back(ev);
    }

    // 3. Read & parse settings.csv (rejecting duplicate keys and preserving unrelated settings)
    std::vector<std::pair<std::string, std::string>> settingPairs;
    if (!CsvUtils::parseSettingsFile(settingsPath(), settingPairs, errorMessage)) {
        return false;
    }

    int persistedCmpNext = 1001;
    int persistedEvtNext = 1001;
    std::vector<std::pair<std::string, std::string>> extraSettings;

    for (const auto& kv : settingPairs) {
        if (kv.first == "nextComplaintNum") {
            if (!parsePositiveInt(kv.second, persistedCmpNext)) {
                errorMessage = "Invalid nextComplaintNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextEventNum") {
            if (!parsePositiveInt(kv.second, persistedEvtNext)) {
                errorMessage = "Invalid nextEventNum in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    cachedExtraSettings = extraSettings;
    tempNextComplaintNum = std::max(persistedCmpNext, maxComplaintNum + 1);
    tempNextEventNum = std::max(persistedEvtNext, maxEventNum + 1);

    outComplaints.swap(tempComplaints);
    outEvents.swap(tempEvents);
    outNextComplaintNum = tempNextComplaintNum;
    outNextEventNum = tempNextEventNum;
    return true;
}

bool ComplaintRepository::saveAll(const std::vector<Complaint>& complaints,
                                  const std::vector<ComplaintEvent>& events,
                                  int nextComplaintNum,
                                  int nextEventNum,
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

    // Preserve any unrelated settings on disk (supports both post-load and direct saveAll calls)
    std::vector<std::pair<std::string, std::string>> extraSettings = cachedExtraSettings;
    if (fs::exists(settingsPath(), ec)) {
        std::vector<std::pair<std::string, std::string>> diskExtra;
        if (!readExtraSettingsFromDisk(diskExtra, errorMessage)) {
            return false;
        }
        extraSettings = diskExtra;
        cachedExtraSettings = diskExtra;
    }

    std::vector<CsvUtils::StagedFileSpec> files = {
        {complaintsPath(), complaintsPath() + ".tmp", complaintsPath() + ".bak",
         serializeComplaints(complaints)},
        {historyPath(), historyPath() + ".tmp", historyPath() + ".bak",
         serializeHistory(events)},
        {settingsPath(), settingsPath() + ".complaint.tmp", settingsPath() + ".complaint.bak",
         serializeSettings(nextComplaintNum, nextEventNum, extraSettings)}
    };

    const std::vector<std::string> owned = {"nextComplaintNum", "nextEventNum"};
    return CsvUtils::executeStagedCommit(
        dataDir, ".commit_journal", settingsPath(), files, owned,
        simulateWriteFailureFlag, simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag, errorMessage);
}
