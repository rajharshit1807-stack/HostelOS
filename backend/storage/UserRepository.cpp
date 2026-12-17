#include "storage/UserRepository.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> USERS_HEADER = {
    "userId", "name", "role", "passwordHash", "approvalStatus", "active", "createdAt"
};

const std::vector<std::string> STUDENTS_HEADER = {
    "studentId", "userId", "rollNumber", "preferredRoomId"
};

const std::vector<std::string> USER_OWNED_SETTING_KEYS = {
    "nextUserNum", "nextWardenNum", "nextStudentNum", "authBootstrapped"
};

bool isUserOwnedSettingKey(const std::string& key) {
    for (const auto& k : USER_OWNED_SETTING_KEYS) {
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

bool parsePositiveInt(const std::string& s, int& outVal) {
    if (s.empty()) return false;
    long long val = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
        val = val * 10 + (ch - '0');
        if (val > 1000000000LL) return false;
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

std::string normalizeLower(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    std::string out;
    for (std::size_t i = start; i < end; ++i) {
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    }
    return out;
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

UserRepository::UserRepository(const std::string& dataDir)
    : dataDir(dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string UserRepository::usersPath() const { return dataDir + "/users.csv"; }
std::string UserRepository::studentsPath() const { return dataDir + "/students.csv"; }
std::string UserRepository::settingsPath() const { return dataDir + "/settings.csv"; }
std::string UserRepository::journalPath() const { return dataDir + "/.user_commit_journal"; }

void UserRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void UserRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void UserRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::string UserRepository::serializeUsers(const std::vector<UserAccount>& users) {
    std::string out = CsvUtils::serializeRow(USERS_HEADER);
    for (const UserAccount& u : users) {
        out += CsvUtils::serializeRow({
            u.getUserId(),
            u.getName(),
            u.getRole(),
            u.getPasswordHash(),
            u.getApprovalStatus(),
            u.isActive() ? "1" : "0",
            CsvUtils::formatIsoUtc(u.getCreatedAt())
        });
    }
    return out;
}

std::string UserRepository::serializeStudents(const std::vector<StudentProfile>& students) {
    std::string out = CsvUtils::serializeRow(STUDENTS_HEADER);
    for (const StudentProfile& s : students) {
        out += CsvUtils::serializeRow({
            s.getStudentId(),
            s.getUserId(),
            s.getRollNumber(),
            s.getPreferredRoomId()
        });
    }
    return out;
}

std::string UserRepository::serializeSettings(
    int nextUserNum,
    int nextWardenNum,
    int nextStudentNum,
    bool authBootstrapped,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow({"key", "value"});
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    out += CsvUtils::serializeRow({"nextUserNum", std::to_string(nextUserNum)});
    out += CsvUtils::serializeRow({"nextWardenNum", std::to_string(nextWardenNum)});
    out += CsvUtils::serializeRow({"nextStudentNum", std::to_string(nextStudentNum)});
    out += CsvUtils::serializeRow({"authBootstrapped", authBootstrapped ? "1" : "0"});
    return out;
}

bool UserRepository::readExtraSettingsFromDisk(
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
        if (!isUserOwnedSettingKey(kv.first)) {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool UserRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> permittedTargets = {
        usersPath(), studentsPath(), settingsPath()
    };
    return CsvUtils::recoverTransactionJournal(
        journalPath(),
        settingsPath(),
        permittedTargets,
        USER_OWNED_SETTING_KEYS,
        settingsPath() + ".user.bak",
        simulateBackupRestoreFailureFlag,
        errorMessage);
}

bool UserRepository::initializeMissingFiles(std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasUsers = fs::exists(usersPath(), ec);
    const bool hasStudents = fs::exists(studentsPath(), ec);
    const bool hasSettings = fs::exists(settingsPath(), ec);

    // Security check: if settings.csv already marks authBootstrapped=1, never silently recreate missing auth files!
    if (hasSettings && (!hasUsers || !hasStudents)) {
        std::vector<std::pair<std::string, std::string>> settingsPairs;
        if (!CsvUtils::parseSettingsFile(settingsPath(), settingsPairs, errorMessage)) {
            return false;
        }
        for (const auto& kv : settingsPairs) {
            if (kv.first == "authBootstrapped" && kv.second == "1") {
                errorMessage = "Security error: missing users.csv/students.csv in an already bootstrapped installation; initial setup will not reopen.";
                return false;
            }
        }
    }

    if (!hasUsers && hasStudents) {
        bool stuHasRows = false;
        if (!csvHasDataRows(studentsPath(), STUDENTS_HEADER, stuHasRows, errorMessage)) {
            return false;
        }
        if (stuHasRows) {
            errorMessage = "Inconsistency error: '" + studentsPath() +
                           "' has records, but '" + usersPath() + "' is missing.";
            return false;
        }
    }
    if (hasUsers && !hasStudents) {
        bool usersHaveRows = false;
        if (!csvHasDataRows(usersPath(), USERS_HEADER, usersHaveRows, errorMessage)) {
            return false;
        }
        if (usersHaveRows) {
            errorMessage = "Inconsistency error: '" + usersPath() +
                           "' exists with records, but '" + studentsPath() + "' is missing.";
            return false;
        }
    }

    if (!hasUsers && !CsvUtils::writeFileSafely(usersPath(), CsvUtils::serializeRow(USERS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasStudents && !CsvUtils::writeFileSafely(studentsPath(), CsvUtils::serializeRow(STUDENTS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".user_commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize settings.csv while another transaction journal is unresolved: " +
                           otherJournal;
            return false;
        }
        if (!CsvUtils::writeFileSafely(settingsPath(),
                                       serializeSettings(101, 101, 101, false, {}),
                                       errorMessage)) {
            return false;
        }
    }
    return true;
}

bool UserRepository::loadAll(std::vector<UserAccount>& outUsers,
                             std::vector<StudentProfile>& outStudents,
                             int& outNextUserNum,
                             int& outNextWardenNum,
                             int& outNextStudentNum,
                             bool& outAuthBootstrapped,
                             std::string& errorMessage) const {
    errorMessage.clear();
    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }
    if (!initializeMissingFiles(errorMessage)) {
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

    // 1. users.csv
    std::vector<std::vector<std::string>> userRows;
    if (!readAndParse(usersPath(), USERS_HEADER, userRows)) return false;

    std::vector<UserAccount> tempUsers;
    std::unordered_map<std::string, std::string> roleByUserId;
    int maxUserNum = 100, maxWardenNum = 100;

    for (std::size_t r = 1; r < userRows.size(); ++r) {
        const auto& row = userRows[r];
        if (row.size() != USERS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + usersPath() + "'.";
            return false;
        }
        bool active = false;
        std::time_t createdAt = 0;
        if (!parseBoolFlag(row[5], active) || !CsvUtils::parseIsoUtc(row[6], createdAt)) {
            errorMessage = "Invalid flag or createdAt timestamp on row " +
                           std::to_string(r + 1) + " in '" + usersPath() + "'.";
            return false;
        }
        UserAccount ua(row[0], row[1], row[2], row[3], row[4], active, createdAt);
        if (!ua.isValid()) {
            errorMessage = "Invalid user account record (or invalid password hash) for '" +
                           row[0] + "' on row " + std::to_string(r + 1) + " in '" + usersPath() + "'.";
            return false;
        }
        if (roleByUserId.count(ua.getUserId()) > 0) {
            errorMessage = "Duplicate userId '" + ua.getUserId() + "' in '" + usersPath() + "'.";
            return false;
        }
        roleByUserId[ua.getUserId()] = ua.getRole();
        tempUsers.push_back(ua);
        maxUserNum = std::max(maxUserNum, extractIdSuffix(ua.getUserId(), "USR-"));
        maxWardenNum = std::max(maxWardenNum, extractIdSuffix(ua.getUserId(), "WRD-"));
    }

    // 2. students.csv
    std::vector<std::vector<std::string>> studentRows;
    if (!readAndParse(studentsPath(), STUDENTS_HEADER, studentRows)) return false;

    std::vector<StudentProfile> tempStudents;
    std::unordered_set<std::string> seenStudentIds;
    std::unordered_set<std::string> seenLinkedUserIds;
    std::unordered_set<std::string> seenRollNumbers;
    int maxStudentNum = 100;

    for (std::size_t r = 1; r < studentRows.size(); ++r) {
        const auto& row = studentRows[r];
        if (row.size() != STUDENTS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + studentsPath() + "'.";
            return false;
        }
        StudentProfile sp(row[0], row[1], row[2], row[3]);
        if (!sp.isValid()) {
            errorMessage = "Invalid student profile on row " + std::to_string(r + 1) + " in '" + studentsPath() + "'.";
            return false;
        }
        if (seenStudentIds.count(sp.getStudentId()) > 0) {
            errorMessage = "Duplicate studentId '" + sp.getStudentId() + "' in '" + studentsPath() + "'.";
            return false;
        }
        auto roleIt = roleByUserId.find(sp.getUserId());
        if (roleIt == roleByUserId.end() || roleIt->second != "Student") {
            errorMessage = "Student profile '" + sp.getStudentId() + "' references missing or non-Student user '" +
                           sp.getUserId() + "'.";
            return false;
        }
        if (seenLinkedUserIds.count(sp.getUserId()) > 0) {
            errorMessage = "Duplicate student profile for userId '" + sp.getUserId() + "'.";
            return false;
        }
        const std::string normRoll = normalizeLower(sp.getRollNumber());
        if (seenRollNumbers.count(normRoll) > 0) {
            errorMessage = "Duplicate rollNumber '" + sp.getRollNumber() + "' in '" + studentsPath() + "'.";
            return false;
        }
        seenStudentIds.insert(sp.getStudentId());
        seenLinkedUserIds.insert(sp.getUserId());
        seenRollNumbers.insert(normRoll);
        tempStudents.push_back(sp);
        maxStudentNum = std::max(maxStudentNum, extractIdSuffix(sp.getStudentId(), "STU-"));
    }

    // Ensure every Student user account has a matching StudentProfile row
    for (const UserAccount& ua : tempUsers) {
        if (ua.getRole() == "Student" && seenLinkedUserIds.count(ua.getUserId()) == 0) {
            errorMessage = "Student user '" + ua.getUserId() + "' is missing its profile row in '" +
                           studentsPath() + "'.";
            return false;
        }
    }

    // 3. settings.csv
    std::vector<std::pair<std::string, std::string>> allSettings;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allSettings, errorMessage)) {
        return false;
    }

    int persistedUserNext = 101, persistedWardenNext = 101, persistedStudentNext = 101;
    bool persistedBootstrapped = false;
    std::vector<std::pair<std::string, std::string>> extraSettings;

    for (const auto& kv : allSettings) {
        if (kv.first == "nextUserNum") {
            if (!parsePositiveInt(kv.second, persistedUserNext)) {
                errorMessage = "Invalid nextUserNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextWardenNum") {
            if (!parsePositiveInt(kv.second, persistedWardenNext)) {
                errorMessage = "Invalid nextWardenNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextStudentNum") {
            if (!parsePositiveInt(kv.second, persistedStudentNext)) {
                errorMessage = "Invalid nextStudentNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "authBootstrapped") {
            if (!parseBoolFlag(kv.second, persistedBootstrapped)) {
                errorMessage = "Invalid authBootstrapped flag in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    // Once user records exist or authBootstrapped is true, never revert to uninitialized state
    const bool finalBootstrapped = persistedBootstrapped || !tempUsers.empty();

    cachedExtraSettings = extraSettings;
    outUsers.swap(tempUsers);
    outStudents.swap(tempStudents);
    outNextUserNum = std::max(persistedUserNext, maxUserNum + 1);
    outNextWardenNum = std::max(persistedWardenNext, maxWardenNum + 1);
    outNextStudentNum = std::max(persistedStudentNext, maxStudentNum + 1);
    outAuthBootstrapped = finalBootstrapped;
    return true;
}

bool UserRepository::saveAll(const std::vector<UserAccount>& users,
                             const std::vector<StudentProfile>& students,
                             int nextUserNum,
                             int nextWardenNum,
                             int nextStudentNum,
                             bool authBootstrapped,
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
    if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".user_commit_journal", otherJournal, errorMessage)) {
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
        {usersPath(), usersPath() + ".tmp", usersPath() + ".bak", serializeUsers(users)},
        {studentsPath(), studentsPath() + ".tmp", studentsPath() + ".bak", serializeStudents(students)},
        {settingsPath(), settingsPath() + ".user.tmp", settingsPath() + ".user.bak",
         serializeSettings(nextUserNum, nextWardenNum, nextStudentNum, authBootstrapped, extraSettings)}
    };

    return CsvUtils::executeStagedCommit(
        dataDir,
        ".user_commit_journal",
        settingsPath(),
        files,
        USER_OWNED_SETTING_KEYS,
        simulateWriteFailureFlag,
        simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag,
        errorMessage);
}
