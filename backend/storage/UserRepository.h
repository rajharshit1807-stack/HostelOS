#ifndef USER_REPOSITORY_H
#define USER_REPOSITORY_H

#include <string>
#include <utility>
#include <vector>
#include "models/StudentProfile.h"
#include "models/UserAccount.h"

// Handles CSV persistence for users.csv, students.csv, and auth state/counters in settings.csv
// using .user_commit_journal and repository-scoped settings backup/temp files.
class UserRepository {
private:
    std::string dataDir;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;

    std::string usersPath() const;
    std::string studentsPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    bool readExtraSettingsFromDisk(std::vector<std::pair<std::string, std::string>>& outExtra,
                                   std::string& errorMessage) const;
    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    explicit UserRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    static std::string serializeUsers(const std::vector<UserAccount>& users);
    static std::string serializeStudents(const std::vector<StudentProfile>& students);
    static std::string serializeSettings(int nextUserNum,
                                         int nextWardenNum,
                                         int nextStudentNum,
                                         bool authBootstrapped,
                                         const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool initializeMissingFiles(std::string& errorMessage) const;

    bool loadAll(std::vector<UserAccount>& outUsers,
                 std::vector<StudentProfile>& outStudents,
                 int& outNextUserNum,
                 int& outNextWardenNum,
                 int& outNextStudentNum,
                 bool& outAuthBootstrapped,
                 std::string& errorMessage) const;

    bool saveAll(const std::vector<UserAccount>& users,
                 const std::vector<StudentProfile>& students,
                 int nextUserNum,
                 int nextWardenNum,
                 int nextStudentNum,
                 bool authBootstrapped,
                 std::string& errorMessage) const;
};

#endif
