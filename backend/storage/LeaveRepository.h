#ifndef LEAVE_REPOSITORY_H
#define LEAVE_REPOSITORY_H

#include <string>
#include <utility>
#include <vector>
#include "models/LeaveRequest.h"

// Handles CSV persistence for leave_requests.csv and leave counter (nextLeaveNum) in settings.csv
// using .leave_commit_journal and repository-scoped settings backup/temp files.
class LeaveRepository {
private:
    std::string dataDir;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;

    std::string leaveRequestsPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    bool readExtraSettingsFromDisk(std::vector<std::pair<std::string, std::string>>& outExtra,
                                   std::string& errorMessage) const;
    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    explicit LeaveRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    static std::string serializeLeaveRequests(const std::vector<LeaveRequest>& requests);
    static std::string serializeSettings(int nextLeaveNum,
                                         const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool initializeMissingFiles(std::string& errorMessage) const;

    bool loadAll(std::vector<LeaveRequest>& outRequests,
                 int& outNextLeaveNum,
                 std::string& errorMessage) const;

    bool saveAll(const std::vector<LeaveRequest>& requests,
                 int nextLeaveNum,
                 std::string& errorMessage) const;
};

#endif
