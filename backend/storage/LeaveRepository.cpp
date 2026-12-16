#include "storage/LeaveRepository.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> LEAVE_REQUESTS_HEADER = {
    "leaveId", "studentId", "departureAt", "returnAt", "reason",
    "status", "createdAt", "updatedAt", "decidedAt", "decidedBy", "decisionNote"
};

const std::vector<std::string> LEAVE_OWNED_SETTING_KEYS = {
    "nextLeaveNum"
};

bool isLeaveOwnedSettingKey(const std::string& key) {
    for (const auto& k : LEAVE_OWNED_SETTING_KEYS) {
        if (k == key) return true;
    }
    return false;
}

bool parsePositiveInt(const std::string& s, int& outVal) {
    if (s.empty()) return false;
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
    if (val <= 0) return false;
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

} // namespace

LeaveRepository::LeaveRepository(const std::string& dataDir)
    : dataDir(dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string LeaveRepository::leaveRequestsPath() const { return dataDir + "/leave_requests.csv"; }
std::string LeaveRepository::settingsPath() const { return dataDir + "/settings.csv"; }
std::string LeaveRepository::journalPath() const { return dataDir + "/.leave_commit_journal"; }

void LeaveRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void LeaveRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void LeaveRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::string LeaveRepository::serializeLeaveRequests(const std::vector<LeaveRequest>& requests) {
    std::string out = CsvUtils::serializeRow(LEAVE_REQUESTS_HEADER);
    for (const LeaveRequest& req : requests) {
        out += CsvUtils::serializeRow({
            req.getLeaveId(),
            req.getStudentId(),
            CsvUtils::formatIsoUtc(req.getDepartureAt()),
            CsvUtils::formatIsoUtc(req.getReturnAt()),
            req.getReason(),
            req.getStatus(),
            CsvUtils::formatIsoUtc(req.getCreatedAt()),
            CsvUtils::formatIsoUtc(req.getUpdatedAt()),
            CsvUtils::formatIsoUtc(req.getDecidedAt()),
            req.getDecidedBy(),
            req.getDecisionNote()
        });
    }
    return out;
}

std::string LeaveRepository::serializeSettings(
    int nextLeaveNum,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow({"key", "value"});
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    out += CsvUtils::serializeRow({"nextLeaveNum", std::to_string(nextLeaveNum)});
    return out;
}

bool LeaveRepository::readExtraSettingsFromDisk(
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
        if (!isLeaveOwnedSettingKey(kv.first)) {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool LeaveRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> permittedTargets = {
        leaveRequestsPath(), settingsPath()
    };
    return CsvUtils::recoverTransactionJournal(
        journalPath(),
        settingsPath(),
        permittedTargets,
        LEAVE_OWNED_SETTING_KEYS,
        settingsPath() + ".leave.bak",
        simulateBackupRestoreFailureFlag,
        errorMessage);
}

bool LeaveRepository::initializeMissingFiles(std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasLeaves = fs::exists(leaveRequestsPath(), ec);
    if (ec) {
        errorMessage = "Failed to inspect '" + leaveRequestsPath() + "': " + ec.message();
        return false;
    }
    const bool hasSettings = fs::exists(settingsPath(), ec);
    if (ec) {
        errorMessage = "Failed to inspect '" + settingsPath() + "': " + ec.message();
        return false;
    }

    if (!hasLeaves) {
        if (!CsvUtils::writeFileSafely(leaveRequestsPath(),
                                       CsvUtils::serializeRow(LEAVE_REQUESTS_HEADER),
                                       errorMessage)) {
            return false;
        }
    }

    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".leave_commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize settings.csv while another transaction journal is unresolved: " +
                           otherJournal;
            return false;
        }
        if (!CsvUtils::writeFileSafely(settingsPath(),
                                       serializeSettings(1001, {}),
                                       errorMessage)) {
            return false;
        }
    }
    return true;
}

bool LeaveRepository::loadAll(std::vector<LeaveRequest>& outRequests,
                              int& outNextLeaveNum,
                              std::string& errorMessage) const {
    errorMessage.clear();
    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }
    if (!initializeMissingFiles(errorMessage)) {
        return false;
    }

    std::string text;
    bool exists = false;
    if (!CsvUtils::readFile(leaveRequestsPath(), text, exists, errorMessage)) {
        return false;
    }
    if (!exists || text.empty()) {
        errorMessage = "Malformed CSV: '" + leaveRequestsPath() + "' is empty (missing header).";
        return false;
    }

    std::vector<std::vector<std::string>> rows;
    if (!CsvUtils::parseContent(text, rows, errorMessage)) {
        errorMessage = "In '" + leaveRequestsPath() + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != LEAVE_REQUESTS_HEADER) {
        errorMessage = "Invalid CSV header in '" + leaveRequestsPath() + "'.";
        return false;
    }

    std::vector<LeaveRequest> tempRequests;
    std::unordered_set<std::string> seenIds;
    int maxLeaveNum = 1000;

    for (std::size_t r = 1; r < rows.size(); ++r) {
        const auto& row = rows[r];
        if (row.size() != LEAVE_REQUESTS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" +
                           leaveRequestsPath() + "': expected " +
                           std::to_string(LEAVE_REQUESTS_HEADER.size()) + " columns.";
            return false;
        }
        if (seenIds.count(row[0]) > 0) {
            errorMessage = "Duplicate leaveId '" + row[0] + "' in '" + leaveRequestsPath() + "'.";
            return false;
        }

        std::time_t depAt = 0, retAt = 0, creAt = 0, updAt = 0, decAt = 0;
        if (!CsvUtils::parseIsoUtc(row[2], depAt) ||
            !CsvUtils::parseIsoUtc(row[3], retAt) ||
            !CsvUtils::parseIsoUtc(row[6], creAt) ||
            !CsvUtils::parseIsoUtc(row[7], updAt)) {
            errorMessage = "Invalid required timestamp on row " + std::to_string(r + 1) +
                           " in '" + leaveRequestsPath() + "'.";
            return false;
        }
        if (!row[8].empty() && !CsvUtils::parseIsoUtc(row[8], decAt)) {
            errorMessage = "Invalid decidedAt timestamp on row " + std::to_string(r + 1) +
                           " in '" + leaveRequestsPath() + "'.";
            return false;
        }

        LeaveRequest req(row[0], row[1], depAt, retAt, row[4], row[5],
                         creAt, updAt, decAt, row[9], row[10]);
        if (!req.isValid()) {
            errorMessage = "Invalid leave record for '" + row[0] + "' on row " +
                           std::to_string(r + 1) + " in '" + leaveRequestsPath() + "'.";
            return false;
        }
        seenIds.insert(row[0]);
        tempRequests.push_back(req);
        maxLeaveNum = std::max(maxLeaveNum, extractIdSuffix(row[0], "LV-"));
    }

    std::vector<std::pair<std::string, std::string>> allSettings;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allSettings, errorMessage)) {
        return false;
    }

    int persistedNext = 1001;
    std::vector<std::pair<std::string, std::string>> extraSettings;
    for (const auto& kv : allSettings) {
        if (kv.first == "nextLeaveNum") {
            if (!parsePositiveInt(kv.second, persistedNext)) {
                errorMessage = "Invalid nextLeaveNum in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    cachedExtraSettings = extraSettings;
    outRequests.swap(tempRequests);
    outNextLeaveNum = std::max(persistedNext, maxLeaveNum + 1);
    return true;
}

bool LeaveRepository::saveAll(const std::vector<LeaveRequest>& requests,
                              int nextLeaveNum,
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
    if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".leave_commit_journal", otherJournal, errorMessage)) {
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
        {leaveRequestsPath(), leaveRequestsPath() + ".tmp", leaveRequestsPath() + ".bak",
         serializeLeaveRequests(requests)},
        {settingsPath(), settingsPath() + ".leave.tmp", settingsPath() + ".leave.bak",
         serializeSettings(nextLeaveNum, extraSettings)}
    };

    return CsvUtils::executeStagedCommit(
        dataDir,
        ".leave_commit_journal",
        settingsPath(),
        files,
        LEAVE_OWNED_SETTING_KEYS,
        simulateWriteFailureFlag,
        simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag,
        errorMessage);
}
