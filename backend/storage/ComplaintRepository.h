#ifndef COMPLAINT_REPOSITORY_H
#define COMPLAINT_REPOSITORY_H

#include <string>
#include <utility>
#include <vector>
#include "Complaint.h"
#include "models/ComplaintEvent.h"

// Centralized CSV repository for complaints.csv, complaint_history.csv, and settings.csv
class ComplaintRepository {
private:
    std::string dataDir;
    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    std::string complaintsPath() const;
    std::string historyPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    static std::string serializeComplaints(const std::vector<Complaint>& complaints);
    static std::string serializeHistory(const std::vector<ComplaintEvent>& events);
    static std::string serializeSettings(
        int nextComplaintNum,
        int nextEventNum,
        const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool readExtraSettingsFromDisk(
        std::vector<std::pair<std::string, std::string>>& outExtra,
        std::string& errorMessage) const;

    // Recovers any interrupted multi-file commit recorded in .commit_journal
    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    explicit ComplaintRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    // Initializes missing CSV files safely (refuses if history is missing for existing complaints)
    bool initializeMissingFiles(std::string& errorMessage) const;

    // Loads and validates complaints, history events, and ID counters from CSV
    bool loadAll(std::vector<Complaint>& outComplaints,
                 std::vector<ComplaintEvent>& outEvents,
                 int& outNextComplaintNum,
                 int& outNextEventNum,
                 std::string& errorMessage) const;

    // Staged multi-file commit with .commit_journal, .tmp files, .bak backups, and rollback
    bool saveAll(const std::vector<Complaint>& complaints,
                 const std::vector<ComplaintEvent>& events,
                 int nextComplaintNum,
                 int nextEventNum,
                 std::string& errorMessage) const;
};

#endif
