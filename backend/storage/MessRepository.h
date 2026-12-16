#ifndef MESS_REPOSITORY_H
#define MESS_REPOSITORY_H

#include <ctime>
#include <string>
#include <utility>
#include <vector>
#include "models/MealCountRecord.h"
#include "models/MealDeadline.h"
#include "models/MealPreference.h"
#include "models/MessMenuEntry.h"

// Handles CSV persistence for mess_menu.csv, meal_deadlines.csv, meal_preferences.csv,
// meal_counts.csv, and mess configuration/watermarks in settings.csv.
class MessRepository {
private:
    std::string dataDir;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;

    std::string menuPath() const;
    std::string deadlinesPath() const;
    std::string preferencesPath() const;
    std::string countsPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    static std::vector<MessMenuEntry> createDefaultMenu();
    static std::vector<MealDeadline> createDefaultDeadlines();

    bool readExtraSettingsFromDisk(std::vector<std::pair<std::string, std::string>>& outExtra,
                                   std::string& errorMessage) const;
    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    static const int DEFAULT_TZ_OFFSET_MINUTES = 330; // Asia/Kolkata UTC+05:30

    explicit MessRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    static std::string serializeMenu(const std::vector<MessMenuEntry>& menu);
    static std::string serializeDeadlines(const std::vector<MealDeadline>& deadlines);
    static std::string serializePreferences(const std::vector<MealPreference>& preferences);
    static std::string serializeCounts(const std::vector<MealCountRecord>& counts);
    static std::string serializeSettings(std::time_t initializedAt,
                                         std::time_t finalizedAt,
                                         int tzOffsetMinutes,
                                         const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool initializeMissingFiles(std::time_t initNow, std::string& errorMessage) const;

    bool loadAll(std::vector<MessMenuEntry>& outMenu,
                 std::vector<MealDeadline>& outDeadlines,
                 std::vector<MealPreference>& outPreferences,
                 std::vector<MealCountRecord>& outCounts,
                 std::time_t& outInitializedAt,
                 std::time_t& outFinalizedAt,
                 int& outTzOffsetMinutes,
                 std::string& errorMessage,
                 std::time_t defaultInitNow = std::time(nullptr),
                 bool* outNeedsPersistInit = nullptr) const;

    bool saveAll(const std::vector<MessMenuEntry>& menu,
                 const std::vector<MealDeadline>& deadlines,
                 const std::vector<MealPreference>& preferences,
                 const std::vector<MealCountRecord>& counts,
                 std::time_t initializedAt,
                 std::time_t finalizedAt,
                 int tzOffsetMinutes,
                 std::string& errorMessage) const;
};

#endif
