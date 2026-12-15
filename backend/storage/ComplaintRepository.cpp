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

const std::vector<std::string> SETTINGS_HEADER = {"key", "value"};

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

bool writeRawText(const std::string& path, const std::string& content, std::string& errorMessage) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        errorMessage = "Unable to open file for writing: " + path;
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) {
        errorMessage = "Write failed for file: " + path;
        return false;
    }
    return true;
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
    std::string out = CsvUtils::serializeRow(SETTINGS_HEADER);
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
    std::string settingsText;
    bool exists = false;
    if (!CsvUtils::readFile(settingsPath(), settingsText, exists, errorMessage)) {
        return false;
    }
    if (!exists || settingsText.empty()) {
        return true;
    }

    std::vector<std::vector<std::string>> rows;
    if (!CsvUtils::parseContent(settingsText, rows, errorMessage)) {
        errorMessage = "In '" + settingsPath() + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != SETTINGS_HEADER) {
        errorMessage = "Invalid or missing header in '" + settingsPath() + "'.";
        return false;
    }

    for (std::size_t r = 1; r < rows.size(); ++r) {
        if (rows[r].size() != 2) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + settingsPath() + "'.";
            return false;
        }
        const std::string& key = rows[r][0];
        if (key != "nextComplaintNum" && key != "nextEventNum") {
            outExtra.push_back({key, rows[r][1]});
        }
    }
    return true;
}

bool ComplaintRepository::recoverPendingTransaction(std::string& errorMessage) const {
    std::error_code ec;
    if (!fs::exists(journalPath(), ec)) {
        return true;
    }
    if (ec) {
        errorMessage = "Failed to inspect commit journal: " + ec.message();
        return false;
    }

    std::string journalContent;
    bool exists = false;
    if (!CsvUtils::readFile(journalPath(), journalContent, exists, errorMessage)) {
        return false;
    }

    std::istringstream iss(journalContent);
    std::string line;
    std::string state;
    struct JournalTarget {
        std::string target;
        bool hadOriginal = false;
    };
    std::vector<JournalTarget> entries;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (line.compare(0, 6, "STATE=") == 0) {
            state = line.substr(6);
            continue;
        }
        std::size_t sep = line.rfind('|');
        if (sep == std::string::npos || sep + 1 >= line.size()) {
            errorMessage = "Malformed commit journal entry in '" + journalPath() + "'.";
            return false;
        }
        std::string targetPath = line.substr(0, sep);
        std::string flag = line.substr(sep + 1);
        if (flag != "0" && flag != "1") {
            errorMessage = "Malformed commit journal flag in '" + journalPath() + "'.";
            return false;
        }
        entries.push_back(JournalTarget{targetPath, flag == "1"});
    }

    if (state != "PREPARED" && state != "COMMITTING") {
        errorMessage = "Corrupted commit journal state in '" + journalPath() + "'.";
        return false;
    }

    // If crash occurred while COMMITTING, roll back all targets to their .bak snapshots
    if (state == "COMMITTING") {
        for (const auto& entry : entries) {
            std::string bak = entry.target + ".bak";
            if (entry.hadOriginal) {
                if (!fs::exists(bak, ec) || ec) {
                    errorMessage = "Interrupted commit recovery failed: missing backup '" + bak + "'.";
                    return false;
                }
                if (simulateBackupRestoreFailureFlag) {
                    errorMessage = "Interrupted commit recovery failed: simulated backup restore failure for '" +
                                   entry.target + "'.";
                    return false;
                }
                fs::copy_file(bak, entry.target, fs::copy_options::overwrite_existing, ec);
                if (ec) {
                    errorMessage = "Interrupted commit recovery failed restoring '" +
                                   entry.target + "' from '" + bak + "': " + ec.message();
                    return false;
                }
            } else if (fs::exists(entry.target, ec)) {
                fs::remove(entry.target, ec);
                if (ec) {
                    errorMessage = "Interrupted commit recovery failed removing partial '" +
                                   entry.target + "': " + ec.message();
                    return false;
                }
            }
        }
    }

    // Clean up any leftover .tmp files and the resolved journal
    for (const auto& entry : entries) {
        fs::remove(entry.target + ".tmp", ec);
    }
    fs::remove(journalPath(), ec);
    if (ec) {
        errorMessage = "Recovered files, but failed to remove commit journal '" +
                       journalPath() + "': " + ec.message();
        return false;
    }
    return true;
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

    // 3. Read & parse settings.csv (preserving any unrelated settings)
    std::string settingsText;
    if (!CsvUtils::readFile(settingsPath(), settingsText, exists, errorMessage)) {
        return false;
    }
    if (settingsText.empty()) {
        errorMessage = "Malformed CSV: '" + settingsPath() + "' is empty (missing header).";
        return false;
    }

    std::vector<std::vector<std::string>> settingRows;
    if (!CsvUtils::parseContent(settingsText, settingRows, errorMessage)) {
        errorMessage = "In '" + settingsPath() + "': " + errorMessage;
        return false;
    }
    if (settingRows.empty() || settingRows[0] != SETTINGS_HEADER) {
        errorMessage = "Invalid or missing header in '" + settingsPath() + "'.";
        return false;
    }

    int persistedCmpNext = 1001;
    int persistedEvtNext = 1001;
    std::vector<std::pair<std::string, std::string>> extraSettings;

    for (std::size_t r = 1; r < settingRows.size(); ++r) {
        const auto& row = settingRows[r];
        if (row.size() != 2) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + settingsPath() + "'.";
            return false;
        }
        if (row[0] == "nextComplaintNum") {
            if (!parsePositiveInt(row[1], persistedCmpNext)) {
                errorMessage = "Invalid nextComplaintNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (row[0] == "nextEventNum") {
            if (!parsePositiveInt(row[1], persistedEvtNext)) {
                errorMessage = "Invalid nextEventNum in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back({row[0], row[1]});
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

    struct FilePayload {
        std::string target;
        std::string tmp;
        std::string bak;
        std::string content;
        bool hadOriginal = false;
        bool committed = false;
    };

    std::vector<FilePayload> files = {
        {complaintsPath(), complaintsPath() + ".tmp", complaintsPath() + ".bak",
         serializeComplaints(complaints), false, false},
        {historyPath(), historyPath() + ".tmp", historyPath() + ".bak",
         serializeHistory(events), false, false},
        {settingsPath(), settingsPath() + ".tmp", settingsPath() + ".bak",
         serializeSettings(nextComplaintNum, nextEventNum, extraSettings), false, false}
    };

    if (simulateWriteFailureFlag) {
        errorMessage = "Simulated file write failure; existing CSV files left untouched.";
        return false;
    }

    // Phase 1: Write all .tmp files and create .bak backups of existing originals
    for (auto& f : files) {
        if (!writeRawText(f.tmp, f.content, errorMessage)) {
            for (const auto& cleanup : files) {
                fs::remove(cleanup.tmp, ec);
            }
            return false;
        }

        f.hadOriginal = fs::exists(f.target, ec);
        if (ec) {
            errorMessage = "Unable to inspect target file '" + f.target + "': " + ec.message();
            for (const auto& cleanup : files) {
                fs::remove(cleanup.tmp, ec);
            }
            return false;
        }
        if (f.hadOriginal) {
            fs::copy_file(f.target, f.bak, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                errorMessage = "Failed to create backup '" + f.bak + "': " + ec.message();
                for (const auto& cleanup : files) {
                    fs::remove(cleanup.tmp, ec);
                }
                return false;
            }
        }
    }

    // Write journal in PREPARED state, then transition to COMMITTING
    auto buildJournal = [&](const std::string& state) {
        std::string j = "STATE=" + state + "\n";
        for (const auto& f : files) {
            j += f.target + "|" + (f.hadOriginal ? "1" : "0") + "\n";
        }
        return j;
    };

    if (!writeRawText(journalPath(), buildJournal("PREPARED"), errorMessage) ||
        !writeRawText(journalPath(), buildJournal("COMMITTING"), errorMessage)) {
        for (const auto& cleanup : files) {
            fs::remove(cleanup.tmp, ec);
        }
        fs::remove(journalPath(), ec);
        return false;
    }

    // Phase 2: Replace targets one by one; roll back with checked restoration on failure
    for (std::size_t i = 0; i < files.size(); ++i) {
        auto& f = files[i];
        if (simulateMidCommitCrashFlag && i == 1) {
            // Simulate abrupt termination after complaints.csv replaced, before history/settings
            errorMessage = "Simulated mid-commit crash after replacing '" + files[0].target +
                           "'; commit journal preserved for startup recovery.";
            return false;
        }

        fs::rename(f.tmp, f.target, ec);
        if (ec) {
            std::string commitErr = "Commit failed for '" + f.target + "': " + ec.message();
            bool rollbackOk = true;
            std::string rollbackErr;

            for (const auto& rollback : files) {
                if (!rollback.committed) {
                    continue;
                }
                std::error_code rbEc;
                if (rollback.hadOriginal) {
                    if (!fs::exists(rollback.bak, rbEc) || rbEc) {
                        rollbackOk = false;
                        rollbackErr += " Missing backup '" + rollback.bak + "'.";
                        continue;
                    }
                    if (simulateBackupRestoreFailureFlag) {
                        rollbackOk = false;
                        rollbackErr += " Simulated backup restore failure for '" + rollback.target + "'.";
                        continue;
                    }
                    fs::copy_file(rollback.bak, rollback.target,
                                  fs::copy_options::overwrite_existing, rbEc);
                    if (rbEc) {
                        rollbackOk = false;
                        rollbackErr += " Failed restoring '" + rollback.target + "': " + rbEc.message() + ".";
                    }
                } else {
                    fs::remove(rollback.target, rbEc);
                    if (rbEc) {
                        rollbackOk = false;
                        rollbackErr += " Failed removing '" + rollback.target + "': " + rbEc.message() + ".";
                    }
                }
            }

            for (const auto& cleanup : files) {
                fs::remove(cleanup.tmp, ec);
            }

            if (rollbackOk) {
                fs::remove(journalPath(), ec);
                errorMessage = commitErr + " Rolled back committed files from backup.";
            } else {
                errorMessage = commitErr + " CRITICAL: Backup restoration failed:" + rollbackErr;
            }
            return false;
        }
        f.committed = true;
    }

    // Phase 3: Commit succeeded; remove journal
    fs::remove(journalPath(), ec);
    return true;
}
