#ifndef MESS_MANAGER_H
#define MESS_MANAGER_H

#include <ctime>
#include <string>
#include <unordered_set>
#include <vector>
#include "dsa/ComplaintHashTable.h"
#include "managers/LeaveManager.h"
#include "managers/RoomManager.h"
#include "models/MealCountRecord.h"
#include "models/MealDeadline.h"
#include "models/MealPreference.h"
#include "models/MessMenuEntry.h"
#include "storage/MessRepository.h"

struct MealDemandSummary {
    std::string mealDate;
    std::string meal;
    bool enabled = false;
    bool finalized = false;
    int eligibleResidents = 0;
    int manualOptOuts = 0;
    int leaveExclusions = 0;
    int bothExcluded = 0;
    int totalExcluded = 0;
    int expectedCount = 0;
    std::time_t cutoffAt = 0;
    std::time_t serviceAt = 0;
    std::time_t finalisedAt = 0;
};

/*
 * Central service layer for PRD v2.0 Mess Management (MESS-01..05):
 * - Weekly menu configuration (21 slots, defaults enabled with "Menu not configured").
 * - Meal deadlines & service times in Asia/Kolkata (UTC+05:30).
 * - Student meal opt-outs and cancellations strictly before cutoff.
 * - Cross-module eligibility using active RoomAllocations and approved LeaveRequests [dep, ret)
 *   without double-counting students who have both approved leave and manual opt-out.
 * - Historical missed-cutoff finalization reconstructed as of original cutoffAt with watermark guard.
 */
class MessManager {
private:
    std::vector<MessMenuEntry> menuEntries;
    std::vector<MealDeadline> deadlines;
    std::vector<MealPreference> preferences;
    std::vector<MealCountRecord> finalizedCounts;

    ComplaintHashTable<std::size_t> menuIndex;
    ComplaintHashTable<std::size_t> deadlineIndex;
    ComplaintHashTable<std::size_t> preferenceIndex;
    ComplaintHashTable<std::size_t> countIndex;

    std::unordered_set<std::string> knownStudentIds;
    std::unordered_set<std::string> knownWardenIds;

    MessRepository repository;
    std::time_t initializedAt;
    std::time_t finalizedAt;
    int tzOffsetMinutes;
    bool initialized;

    bool rebuildIndices(std::string& errorMessage);

    bool saveStateWithRollback(const std::vector<MessMenuEntry>& prevMenu,
                               const std::vector<MealDeadline>& prevDeadlines,
                               const std::vector<MealPreference>& prevPrefs,
                               const std::vector<MealCountRecord>& prevCounts,
                               std::time_t prevInitializedAt,
                               std::time_t prevFinalizedAt,
                               int prevTzOffsetMinutes,
                               std::string& errorMessage);

    int computeDemandAtCutoff(const std::string& mealDate,
                              const std::string& meal,
                              std::time_t cutoffAt,
                              std::time_t serviceAt,
                              const RoomManager& roomManager,
                              const LeaveManager& leaveManager) const;

public:
    explicit MessManager(const std::string& dataDir = "data");

    bool initialize(const RoomManager& roomManager,
                    const LeaveManager& leaveManager,
                    std::string& errorMessage,
                    std::time_t now = std::time(nullptr));

    bool isInitialized() const;
    std::time_t getInitializedAt() const;
    std::time_t getFinalizedAt() const;
    int getTzOffsetMinutes() const;

    // Known demo/registered user management
    void registerKnownStudent(const std::string& studentId);
    void registerKnownWarden(const std::string& wardenId);
    bool isKnownStudent(const std::string& studentId) const;
    bool isKnownWarden(const std::string& wardenId) const;

    // Fault-injection hooks for repository testing
    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    // Menu & Deadline accessors
    std::vector<MessMenuEntry> getWeeklyMenu(const std::string& weekdayFilter = "") const;
    std::vector<MealDeadline> getAllDeadlines() const;
    bool getMenuEntry(const std::string& weekday, const std::string& meal, MessMenuEntry& outEntry) const;
    bool getMealDeadline(const std::string& meal, MealDeadline& outDeadline) const;
    bool computeCutoffAndServiceUtc(const std::string& mealDate,
                                    const std::string& meal,
                                    std::time_t& outCutoffAt,
                                    std::time_t& outServiceAt,
                                    std::string& errorMessage) const;

    // Finalizes any due enabled meals across (finalizedAt, now] using historical state as of cutoffAt
    bool finalizeDueMealCounts(std::time_t now,
                               const RoomManager& roomManager,
                               const LeaveManager& leaveManager,
                               std::string& errorMessage);

    // Warden configuration workflows (auto-finalizes any due meals BEFORE mutating configuration)
    bool updateMenuEntry(const std::string& wardenId,
                         const std::string& weekday,
                         const std::string& meal,
                         const std::string& menuText,
                         bool enabled,
                         const RoomManager& roomManager,
                         const LeaveManager& leaveManager,
                         std::string& errorMessage,
                         std::time_t now = std::time(nullptr));

    bool updateMealDeadline(const std::string& wardenId,
                            const std::string& meal,
                            const std::string& cutoffTime,
                            int dayOffset,
                            const std::string& serviceTime,
                            const RoomManager& roomManager,
                            const LeaveManager& leaveManager,
                            std::string& errorMessage,
                            std::time_t now = std::time(nullptr));

    // Student opt-out workflows
    bool optOutMeal(const std::string& studentId,
                    const std::string& mealDate,
                    const std::string& meal,
                    std::string& errorMessage,
                    std::time_t now = std::time(nullptr));

    bool cancelOptOut(const std::string& studentId,
                      const std::string& mealDate,
                      const std::string& meal,
                      std::string& errorMessage,
                      std::time_t now = std::time(nullptr));

    // Student privacy-checked queries
    bool getStudentPreferences(const std::string& requestingStudentId,
                               const std::string& targetStudentId,
                               std::vector<MealPreference>& outPreferences,
                               std::string& errorMessage) const;

    bool hasStudentOptedOut(const std::string& requestingStudentId,
                            const std::string& targetStudentId,
                            const std::string& mealDate,
                            const std::string& meal,
                            bool& outOptedOut,
                            std::string& errorMessage) const;

    // Warden demand & historical reporting
    bool getMealDemandSummary(const std::string& mealDate,
                              const std::string& meal,
                              const RoomManager& roomManager,
                              const LeaveManager& leaveManager,
                              MealDemandSummary& outSummary,
                              std::string& errorMessage,
                              std::time_t now = std::time(nullptr)) const;

    std::vector<MealCountRecord> getFinalizedCounts(const std::string& fromDate = "",
                                                    const std::string& toDate = "",
                                                    const std::string& mealFilter = "") const;

    // Builds spreadsheet-formula-safe CSV report of finalized counts without modifying stored CSVs
    std::string exportFinalizedCountsReportCsv(const std::string& fromDate = "",
                                             const std::string& toDate = "",
                                             const std::string& mealFilter = "") const;

    // Returns all unique student IDs referenced in persisted meal preferences
    std::vector<std::string> getReferencedStudentIds() const;
};

#endif
