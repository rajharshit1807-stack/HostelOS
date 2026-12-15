#ifndef COMPLAINT_MANAGER_H
#define COMPLAINT_MANAGER_H

#include <ctime>
#include <string>
#include <vector>
#include "Complaint.h"
#include "models/ComplaintEvent.h"
#include "dsa/PriorityHeap.h"
#include "dsa/ComplaintHashTable.h"
#include "dsa/RoutineQueue.h"
#include "dsa/UndoStack.h"
#include "storage/ComplaintRepository.h"

/*
 * Central service layer managing complaint registration, prioritization,
 * lookups, status lifecycle, deadline tracking, undo, history, and CSV persistence.
 * Internal complaint records are encapsulated and never exposed as mutable references.
 */
class ComplaintManager {
private:
    std::vector<Complaint> complaints;
    std::vector<ComplaintEvent> historyEvents;

    ComplaintHashTable<std::size_t> idIndex;
    PriorityHeap priorityHeap;
    RoutineQueue routineQueue;
    UndoStack undoStack;

    ComplaintRepository repository;
    int nextComplaintNum;
    int nextEventNum;
    bool initialized;

    static bool isBlank(const std::string& text);
    std::string generateComplaintId();
    std::string generateEventId();

    // Rebuilds hash index, heap, routine queue, and undo stack from in-memory vectors
    void rebuildIndices();

    // Adds complaint to heap (P1-P3) or routine queue (P4) if status is Pending
    void addToActiveProcessing(const Complaint& c);
    void removeFromActiveProcessing(const std::string& complaintId);

    // Checks if the latest state-modifying event for complaintId matches the undo record
    bool hasConflictingLaterChange(const UndoRecord& rec) const;

    bool saveStateWithRollback(const std::vector<Complaint>& prevComplaints,
                               const std::vector<ComplaintEvent>& prevEvents,
                               int prevNextCmp,
                               int prevNextEvt,
                               std::string& errorMessage);

public:
    explicit ComplaintManager(const std::string& dataDir = "data");

    // Loads persisted CSV data and rebuilds all DSA structures
    bool initialize(std::string& errorMessage);
    bool isInitialized() const;
    void setSimulateWriteFailure(bool shouldFail);

    std::size_t totalComplaints() const;
    std::size_t pendingHeapCount() const;
    std::size_t pendingRoutineQueueCount() const;
    std::size_t undoableActionCount() const;

    // Student operations
    bool registerComplaint(const std::string& studentId,
                           const std::string& roomNumber,
                           const std::string& category,
                           const std::string& issue,
                           const std::string& description,
                           bool isSafetyHazard,
                           std::string& outComplaintId,
                           std::string& errorMessage,
                           std::time_t submittedAt = std::time(nullptr));

    std::vector<Complaint> getStudentComplaints(const std::string& studentId) const;

    bool findComplaintForStudent(const std::string& complaintId,
                                 const std::string& studentId,
                                 Complaint& outComplaint,
                                 std::string& errorMessage) const;

    bool getComplaintHistoryForStudent(const std::string& complaintId,
                                       const std::string& studentId,
                                       std::vector<ComplaintEvent>& outEvents,
                                       std::string& errorMessage) const;

    // Warden read / query operations
    bool findComplaintForWarden(const std::string& complaintId,
                                Complaint& outComplaint) const;

    std::vector<Complaint> getAllComplaints() const;
    std::vector<Complaint> getPrioritizedPendingComplaints() const;
    std::vector<Complaint> getInProgressComplaints() const;

    std::vector<Complaint> getApproachingDeadlineComplaints(
        std::time_t now = std::time(nullptr)) const;

    std::vector<Complaint> getEscalatedComplaints(
        std::time_t now = std::time(nullptr)) const;

    // Empty filter string matches all values; deadlineFilter supports "", "On Track", "Warning", "Escalated", "Resolved"
    std::vector<Complaint> filterComplaints(const std::string& categoryFilter,
                                            const std::string& priorityFilter,
                                            const std::string& statusFilter,
                                            const std::string& deadlineFilter,
                                            std::time_t now = std::time(nullptr)) const;

    std::vector<ComplaintEvent> getAllHistory() const;
    std::vector<ComplaintEvent> getComplaintHistory(const std::string& complaintId) const;

    // Warden write operations
    bool updateComplaintStatus(const std::string& wardenId,
                               const std::string& complaintId,
                               const std::string& newStatus,
                               const std::string& resolutionNotes,
                               std::string& errorMessage,
                               std::time_t now = std::time(nullptr));

    bool overrideComplaintPriority(const std::string& wardenId,
                                   const std::string& complaintId,
                                   const std::string& newPriority,
                                   const std::string& reason,
                                   std::string& errorMessage,
                                   std::time_t now = std::time(nullptr));

    bool undoLastStatusChange(const std::string& wardenId,
                              const std::string& reason,
                              std::string& outUndoneComplaintId,
                              std::string& errorMessage,
                              std::time_t now = std::time(nullptr));
};

#endif
