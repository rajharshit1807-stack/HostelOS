#ifndef LEAVE_MANAGER_H
#define LEAVE_MANAGER_H

#include <ctime>
#include <string>
#include <unordered_set>
#include <vector>
#include "dsa/ComplaintHashTable.h"
#include "dsa/PendingLeaveQueue.h"
#include "models/LeaveRequest.h"
#include "storage/LeaveRepository.h"

/*
 * Central service layer for PRD v2.0 Leave Management (LEAVE-01..04):
 * - Pending -> Approved / Rejected / Cancelled lifecycle (4 statuses strictly).
 * - Overlap validation across Pending & Approved intervals.
 * - FIFO queue of Pending requests preserved across edits and restarts.
 * - Historical leave-cutoff queries for Mess demand reconstruction without double-counting.
 */
class LeaveManager {
private:
    std::vector<LeaveRequest> requests;
    ComplaintHashTable<std::size_t> leaveIdIndex;
    PendingLeaveQueue pendingQueue;

    std::unordered_set<std::string> knownStudentIds;
    std::unordered_set<std::string> knownWardenIds;

    LeaveRepository repository;
    int nextLeaveNum;
    bool initialized;

    static bool isBlank(const std::string& text);
    std::string generateLeaveId();
    bool rebuildIndices(std::string& errorMessage);

    bool hasOverlappingLeave(const std::string& studentId,
                             std::time_t departureAt,
                             std::time_t returnAt,
                             const std::string& excludeLeaveId = "",
                             bool onlyApproved = false) const;

    bool saveStateWithRollback(const std::vector<LeaveRequest>& prevRequests,
                               int prevNextLeaveNum,
                               std::string& errorMessage);

public:
    explicit LeaveManager(const std::string& dataDir = "data");

    bool initialize(std::string& errorMessage);
    bool isInitialized() const;

    // Known demo/registered user management
    void registerKnownStudent(const std::string& studentId);
    void registerKnownWarden(const std::string& wardenId);
    bool isKnownStudent(const std::string& studentId) const;
    bool isKnownWarden(const std::string& wardenId) const;

    // Fault-injection hooks for repository testing
    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    std::size_t totalLeaves() const;
    std::size_t pendingCount() const;

    // Student workflows
    bool submitLeave(const std::string& studentId,
                     std::time_t departureAt,
                     std::time_t returnAt,
                     const std::string& reason,
                     std::string& outLeaveId,
                     std::string& errorMessage,
                     std::time_t now = std::time(nullptr));

    bool editPendingLeave(const std::string& studentId,
                          const std::string& leaveId,
                          std::time_t newDepartureAt,
                          std::time_t newReturnAt,
                          const std::string& newReason,
                          std::string& errorMessage,
                          std::time_t now = std::time(nullptr));

    bool cancelLeave(const std::string& studentId,
                     const std::string& leaveId,
                     std::string& errorMessage,
                     std::time_t now = std::time(nullptr),
                     const std::string& note = "Cancelled by student");

    // Warden workflows
    bool decideLeave(const std::string& wardenId,
                     const std::string& leaveId,
                     bool approve,
                     const std::string& decisionNote,
                     std::string& errorMessage,
                     std::time_t now = std::time(nullptr));

    // Student privacy-safe & ownership-verified queries
    bool getStudentLeaves(const std::string& requestingStudentId,
                          const std::string& targetStudentId,
                          std::vector<LeaveRequest>& outLeaves,
                          std::string& errorMessage) const;

    bool findLeaveForStudent(const std::string& requestingStudentId,
                             const std::string& leaveId,
                             LeaveRequest& outLeave,
                             std::string& errorMessage) const;

    // Warden queries
    bool findLeaveForWarden(const std::string& wardenId,
                            const std::string& leaveId,
                            LeaveRequest& outLeave,
                            std::string& errorMessage) const;

    std::vector<LeaveRequest> getPendingLeavesFifo() const;

    std::vector<LeaveRequest> getAllLeaves(const std::string& statusFilter = "",
                                           std::time_t fromAt = 0,
                                           std::time_t toAt = 0) const;

    // Returns approved leaves where departureAt <= atTimestamp < returnAt
    std::vector<LeaveRequest> getScheduledActiveLeaves(std::time_t atTimestamp) const;

    // Mess integration helper: checks half-open [departureAt, returnAt) against mealServiceTime.
    // When asOfCutoff > 0, considers only leaves approved at or before asOfCutoff for accurate history.
    bool hasApprovedLeaveForMeal(const std::string& studentId,
                                 std::time_t mealServiceTime,
                                 std::time_t asOfCutoff = 0) const;
};

#endif
