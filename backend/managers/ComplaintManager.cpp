#include "managers/ComplaintManager.h"

#include <algorithm>
#include <cctype>

bool ComplaintManager::isBlank(const std::string& text) {
    for (char ch : text) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

ComplaintManager::ComplaintManager(const std::string& dataDir)
    : repository(dataDir), nextComplaintNum(1001), nextEventNum(1001), initialized(false) {}

std::string ComplaintManager::generateComplaintId() {
    std::string id;
    do {
        id = "CMP-" + std::to_string(nextComplaintNum);
        ++nextComplaintNum;
    } while (idIndex.contains(id));
    return id;
}

std::string ComplaintManager::generateEventId() {
    std::string id = "EVT-" + std::to_string(nextEventNum);
    ++nextEventNum;
    return id;
}

void ComplaintManager::addToActiveProcessing(const Complaint& c) {
    if (c.getStatus() != "Pending") {
        return;
    }
    if (c.getPriority() == "P4") {
        routineQueue.enqueueBySubmissionOrder(c.getComplaintId(), c.getCreatedAt());
    } else {
        priorityHeap.push(c.getComplaintId(),
                          Complaint::getPriorityRank(c.getPriority()),
                          c.getCreatedAt());
    }
}

void ComplaintManager::removeFromActiveProcessing(const std::string& complaintId) {
    priorityHeap.remove(complaintId);
    routineQueue.remove(complaintId);
}

void ComplaintManager::rebuildIndices() {
    idIndex.clear();
    priorityHeap.clear();
    routineQueue.clear();
    undoStack.clear();

    std::vector<const Complaint*> routinePending;

    for (std::size_t i = 0; i < complaints.size(); ++i) {
        const Complaint& c = complaints[i];
        idIndex.insert(c.getComplaintId(), i);

        if (c.getStatus() == "Pending") {
            if (c.getPriority() == "P4") {
                routinePending.push_back(&c);
            } else {
                priorityHeap.push(c.getComplaintId(),
                                  Complaint::getPriorityRank(c.getPriority()),
                                  c.getCreatedAt());
            }
        }
    }

    // Preserve FCFS submission order (with numeric ID tie-breaker) when reconstructing P4 queue
    std::sort(routinePending.begin(), routinePending.end(),
              [](const Complaint* a, const Complaint* b) {
                  if (a->getCreatedAt() != b->getCreatedAt()) {
                      return a->getCreatedAt() < b->getCreatedAt();
                  }
                  return Complaint::compareIds(a->getComplaintId(), b->getComplaintId());
              });
    for (const Complaint* c : routinePending) {
        routineQueue.enqueue(c->getComplaintId(), c->getCreatedAt());
    }

    // Reconstruct eligible undo stack chronologically from persisted history
    for (const ComplaintEvent& ev : historyEvents) {
        if (ev.eventType == "STATUS_CHANGE" &&
            ev.oldValue == "Pending" &&
            ev.newValue == "In Progress") {
            undoStack.push(UndoRecord{
                ev.complaintId, ev.oldValue, ev.newValue, ev.actorId, ev.createdAt
            });
        } else if (ev.eventType == "STATUS_UNDO") {
            UndoRecord top;
            if (undoStack.peek(top) && top.complaintId == ev.complaintId) {
                undoStack.pop(top);
            } else {
                undoStack.invalidateComplaint(ev.complaintId);
            }
        } else if (ev.eventType == "PRIORITY_OVERRIDE" ||
                   (ev.eventType == "STATUS_CHANGE" && ev.newValue == "Resolved")) {
            undoStack.invalidateComplaint(ev.complaintId);
        }
    }
}

bool ComplaintManager::hasConflictingLaterChange(const UndoRecord& rec) const {
    for (std::size_t i = historyEvents.size(); i > 0; --i) {
        const ComplaintEvent& ev = historyEvents[i - 1];
        if (ev.complaintId != rec.complaintId) {
            continue;
        }
        // The latest event for this complaint must be the exact Pending -> In Progress transition
        return !(ev.eventType == "STATUS_CHANGE" &&
                 ev.oldValue == "Pending" &&
                 ev.newValue == "In Progress" &&
                 ev.createdAt == rec.actionTimestamp &&
                 ev.actorId == rec.actorId);
    }
    return true;
}

bool ComplaintManager::saveStateWithRollback(const std::vector<Complaint>& prevComplaints,
                                             const std::vector<ComplaintEvent>& prevEvents,
                                             int prevNextCmp,
                                             int prevNextEvt,
                                             std::string& errorMessage) {
    if (repository.saveAll(complaints, historyEvents, nextComplaintNum, nextEventNum, errorMessage)) {
        return true;
    }

    complaints = prevComplaints;
    historyEvents = prevEvents;
    nextComplaintNum = prevNextCmp;
    nextEventNum = prevNextEvt;
    rebuildIndices();
    return false;
}

bool ComplaintManager::initialize(std::string& errorMessage) {
    std::vector<Complaint> loadedComplaints;
    std::vector<ComplaintEvent> loadedEvents;
    int loadedNextCmp = 1001;
    int loadedNextEvt = 1001;

    if (!repository.loadAll(loadedComplaints, loadedEvents,
                            loadedNextCmp, loadedNextEvt, errorMessage)) {
        initialized = false;
        return false;
    }

    complaints.swap(loadedComplaints);
    historyEvents.swap(loadedEvents);
    nextComplaintNum = loadedNextCmp;
    nextEventNum = loadedNextEvt;
    rebuildIndices();
    initialized = true;
    return true;
}

bool ComplaintManager::isInitialized() const {
    return initialized;
}

void ComplaintManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

std::size_t ComplaintManager::totalComplaints() const {
    return complaints.size();
}

std::size_t ComplaintManager::pendingHeapCount() const {
    return priorityHeap.size();
}

std::size_t ComplaintManager::pendingRoutineQueueCount() const {
    return routineQueue.size();
}

std::size_t ComplaintManager::undoableActionCount() const {
    return undoStack.size();
}

bool ComplaintManager::registerComplaint(const std::string& studentId,
                                         const std::string& roomNumber,
                                         const std::string& category,
                                         const std::string& issue,
                                         const std::string& description,
                                         std::string& outComplaintId,
                                         std::string& errorMessage,
                                         std::time_t submittedAt) {
    outComplaintId.clear();
    errorMessage.clear();

    if (!initialized) {
        errorMessage = "ComplaintManager is not initialized.";
        return false;
    }
    if (isBlank(studentId) || isBlank(roomNumber) || isBlank(issue) || isBlank(description)) {
        errorMessage = "Student ID, room number, specific issue, and description are required.";
        return false;
    }
    if (!Complaint::isValidCategory(category)) {
        errorMessage = "Invalid category. Allowed: Electrical, Plumbing, Furniture, Cleaning.";
        return false;
    }
    if (Complaint::isRemovedIssue(issue)) {
        errorMessage = "The 'Hazardous waste' complaint option has been removed. Select a supported hostel issue or describe a custom issue.";
        return false;
    }
    if (submittedAt <= 0) {
        errorMessage = "Invalid submission timestamp.";
        return false;
    }

    const auto prevComplaints = complaints;
    const auto prevEvents = historyEvents;
    const int prevNextCmp = nextComplaintNum;
    const int prevNextEvt = nextEventNum;

    std::string cmpId = generateComplaintId();
    Complaint newComplaint(cmpId, studentId, roomNumber, category, issue,
                           description, submittedAt);
    if (!newComplaint.isValid()) {
        nextComplaintNum = prevNextCmp;
        errorMessage = "Failed to create valid complaint record.";
        return false;
    }

    std::string priorityReason = newComplaint.isSafetyHazard()
        ? "Immediate safety hazard rule -> P1"
        : (newComplaint.getNeedsWardenReview()
               ? "Unknown/other issue -> provisional P3 (flagged for warden review)"
               : "Rule-based assignment from category and specific issue");

    complaints.push_back(newComplaint);
    idIndex.insert(cmpId, complaints.size() - 1);
    addToActiveProcessing(newComplaint);

    historyEvents.push_back(ComplaintEvent{
        generateEventId(), cmpId, studentId, "CREATED",
        "", "Pending", "Complaint registered", submittedAt
    });
    historyEvents.push_back(ComplaintEvent{
        generateEventId(), cmpId, studentId, "PRIORITY_ASSIGNED",
        "", newComplaint.getPriority(), priorityReason, submittedAt
    });

    if (!saveStateWithRollback(prevComplaints, prevEvents, prevNextCmp, prevNextEvt, errorMessage)) {
        return false;
    }

    outComplaintId = cmpId;
    return true;
}

std::vector<Complaint> ComplaintManager::getStudentComplaints(const std::string& studentId) const {
    std::vector<Complaint> result;
    for (const Complaint& c : complaints) {
        if (c.getStudentId() == studentId) {
            result.push_back(c);
        }
    }
    return result;
}

bool ComplaintManager::findComplaintForStudent(const std::string& complaintId,
                                               const std::string& studentId,
                                               Complaint& outComplaint,
                                               std::string& errorMessage) const {
    errorMessage.clear();
    std::size_t idx = 0;
    if (!idIndex.find(complaintId, idx)) {
        errorMessage = "Complaint ID '" + complaintId + "' not found.";
        return false;
    }
    const Complaint& c = complaints[idx];
    if (c.getStudentId() != studentId) {
        errorMessage = "Access denied: complaint '" + complaintId + "' belongs to another student.";
        return false;
    }
    outComplaint = c;
    return true;
}

bool ComplaintManager::getComplaintHistoryForStudent(const std::string& complaintId,
                                                     const std::string& studentId,
                                                     std::vector<ComplaintEvent>& outEvents,
                                                     std::string& errorMessage) const {
    outEvents.clear();
    Complaint owned;
    if (!findComplaintForStudent(complaintId, studentId, owned, errorMessage)) {
        return false;
    }
    outEvents = getComplaintHistory(complaintId);
    return true;
}

bool ComplaintManager::findComplaintForWarden(const std::string& complaintId,
                                              Complaint& outComplaint) const {
    std::size_t idx = 0;
    if (!idIndex.find(complaintId, idx)) {
        return false;
    }
    outComplaint = complaints[idx];
    return true;
}

std::vector<Complaint> ComplaintManager::getAllComplaints() const {
    return complaints;
}

std::vector<Complaint> ComplaintManager::getPrioritizedPendingComplaints() const {
    std::vector<Complaint> ordered;

    // 1. P1-P3 pending complaints from Binary Min-Heap
    std::vector<HeapEntry> heapEntries = priorityHeap.getOrderedEntries();
    for (const HeapEntry& entry : heapEntries) {
        std::size_t idx = 0;
        if (idIndex.find(entry.complaintId, idx)) {
            const Complaint& c = complaints[idx];
            if (c.getStatus() == "Pending" && c.getPriority() != "P4") {
                ordered.push_back(c);
            }
        }
    }

    // 2. P4 pending complaints from FIFO Routine Queue
    std::vector<QueueEntry> queueEntries = routineQueue.getAllEntries();
    for (const QueueEntry& entry : queueEntries) {
        std::size_t idx = 0;
        if (idIndex.find(entry.complaintId, idx)) {
            const Complaint& c = complaints[idx];
            if (c.getStatus() == "Pending" && c.getPriority() == "P4") {
                ordered.push_back(c);
            }
        }
    }

    return ordered;
}

std::vector<Complaint> ComplaintManager::getInProgressComplaints() const {
    std::vector<Complaint> active;
    for (const Complaint& c : complaints) {
        if (c.getStatus() == "In Progress") {
            active.push_back(c);
        }
    }
    std::sort(active.begin(), active.end(), [](const Complaint& a, const Complaint& b) {
        int ra = Complaint::getPriorityRank(a.getPriority());
        int rb = Complaint::getPriorityRank(b.getPriority());
        if (ra != rb) return ra < rb;
        if (a.getCreatedAt() != b.getCreatedAt()) return a.getCreatedAt() < b.getCreatedAt();
        return Complaint::compareIds(a.getComplaintId(), b.getComplaintId());
    });
    return active;
}

std::vector<Complaint> ComplaintManager::getApproachingDeadlineComplaints(std::time_t now) const {
    std::vector<Complaint> result;
    for (const Complaint& c : complaints) {
        if (c.isApproachingDeadline(now)) {
            result.push_back(c);
        }
    }
    return result;
}

std::vector<Complaint> ComplaintManager::getEscalatedComplaints(std::time_t now) const {
    std::vector<Complaint> result;
    for (const Complaint& c : complaints) {
        if (c.isEscalated(now)) {
            result.push_back(c);
        }
    }
    return result;
}

std::vector<Complaint> ComplaintManager::filterComplaints(const std::string& categoryFilter,
                                                          const std::string& priorityFilter,
                                                          const std::string& statusFilter,
                                                          const std::string& deadlineFilter,
                                                          std::time_t now) const {
    std::vector<Complaint> result;
    for (const Complaint& c : complaints) {
        if (!categoryFilter.empty() && c.getCategory() != categoryFilter) {
            continue;
        }
        if (!priorityFilter.empty() && c.getPriority() != priorityFilter) {
            continue;
        }
        if (!statusFilter.empty() && c.getStatus() != statusFilter) {
            continue;
        }
        if (!deadlineFilter.empty()) {
            if (deadlineFilter == "On Track") {
                if (c.getStatus() == "Resolved" || c.isApproachingDeadline(now) || c.isEscalated(now)) {
                    continue;
                }
            } else if (deadlineFilter == "Warning") {
                if (!c.isApproachingDeadline(now)) {
                    continue;
                }
            } else if (deadlineFilter == "Escalated") {
                if (!c.isEscalated(now)) {
                    continue;
                }
            } else if (deadlineFilter == "Resolved") {
                if (c.getStatus() != "Resolved") {
                    continue;
                }
            }
        }
        result.push_back(c);
    }
    return result;
}

std::vector<ComplaintEvent> ComplaintManager::getAllHistory() const {
    return historyEvents;
}

std::vector<ComplaintEvent> ComplaintManager::getComplaintHistory(const std::string& complaintId) const {
    std::vector<ComplaintEvent> result;
    for (const ComplaintEvent& ev : historyEvents) {
        if (ev.complaintId == complaintId) {
            result.push_back(ev);
        }
    }
    return result;
}

bool ComplaintManager::updateComplaintStatus(const std::string& wardenId,
                                             const std::string& complaintId,
                                             const std::string& newStatus,
                                             const std::string& resolutionNotes,
                                             std::string& errorMessage,
                                             std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "ComplaintManager is not initialized.";
        return false;
    }
    if (isBlank(wardenId)) {
        errorMessage = "Warden ID is required.";
        return false;
    }

    std::size_t idx = 0;
    if (!idIndex.find(complaintId, idx)) {
        errorMessage = "Complaint ID '" + complaintId + "' not found.";
        return false;
    }

    const auto prevComplaints = complaints;
    const auto prevEvents = historyEvents;
    const int prevNextCmp = nextComplaintNum;
    const int prevNextEvt = nextEventNum;

    Complaint& c = complaints[idx];
    std::string oldStatus = c.getStatus();

    if (!c.updateStatus(newStatus, resolutionNotes, now)) {
        errorMessage = "Invalid status transition or timestamp/notes for complaint '" + complaintId + "'.";
        return false;
    }

    if (oldStatus == "Pending" && newStatus == "In Progress") {
        removeFromActiveProcessing(complaintId);
        undoStack.push(UndoRecord{complaintId, oldStatus, newStatus, wardenId, now});
    } else if (newStatus == "Resolved") {
        removeFromActiveProcessing(complaintId);
        undoStack.invalidateComplaint(complaintId);
    }

    std::string reason = (newStatus == "Resolved")
        ? resolutionNotes
        : "Warden marked complaint In Progress (offline maintenance coordinated)";

    historyEvents.push_back(ComplaintEvent{
        generateEventId(), complaintId, wardenId, "STATUS_CHANGE",
        oldStatus, newStatus, reason, now
    });

    if (!saveStateWithRollback(prevComplaints, prevEvents, prevNextCmp, prevNextEvt, errorMessage)) {
        return false;
    }
    return true;
}

bool ComplaintManager::overrideComplaintPriority(const std::string& wardenId,
                                                 const std::string& complaintId,
                                                 const std::string& newPriority,
                                                 const std::string& reason,
                                                 std::string& errorMessage,
                                                 std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "ComplaintManager is not initialized.";
        return false;
    }
    if (isBlank(wardenId)) {
        errorMessage = "Warden ID is required.";
        return false;
    }

    std::size_t idx = 0;
    if (!idIndex.find(complaintId, idx)) {
        errorMessage = "Complaint ID '" + complaintId + "' not found.";
        return false;
    }

    const auto prevComplaints = complaints;
    const auto prevEvents = historyEvents;
    const int prevNextCmp = nextComplaintNum;
    const int prevNextEvt = nextEventNum;

    Complaint& c = complaints[idx];
    std::string oldPriority = c.getPriority();

    if (!c.setPriority(newPriority, reason, now)) {
        errorMessage = "Priority override rejected (check priority value, safety hazard lock, resolved status, reason, and timestamp).";
        return false;
    }

    // Update active heap / routine queue if complaint is still Pending
    if (c.getStatus() == "Pending") {
        removeFromActiveProcessing(complaintId);
        addToActiveProcessing(c);
    }

    // Priority override is a later state change that invalidates earlier pending undo for this complaint
    undoStack.invalidateComplaint(complaintId);

    historyEvents.push_back(ComplaintEvent{
        generateEventId(), complaintId, wardenId, "PRIORITY_OVERRIDE",
        oldPriority, newPriority, reason, now
    });

    if (!saveStateWithRollback(prevComplaints, prevEvents, prevNextCmp, prevNextEvt, errorMessage)) {
        return false;
    }
    return true;
}

bool ComplaintManager::undoLastStatusChange(const std::string& wardenId,
                                            const std::string& reason,
                                            std::string& outUndoneComplaintId,
                                            std::string& errorMessage,
                                            std::time_t now) {
    outUndoneComplaintId.clear();
    errorMessage.clear();

    if (!initialized) {
        errorMessage = "ComplaintManager is not initialized.";
        return false;
    }
    if (isBlank(wardenId) || isBlank(reason)) {
        errorMessage = "Warden ID and a non-empty undo reason are required.";
        return false;
    }

    UndoRecord top;
    if (!undoStack.peek(top)) {
        errorMessage = "No eligible status change available to undo.";
        return false;
    }

    std::size_t idx = 0;
    if (!idIndex.find(top.complaintId, idx)) {
        errorMessage = "Undo target complaint '" + top.complaintId + "' not found.";
        return false;
    }

    if (complaints[idx].getStatus() == "Resolved") {
        errorMessage = "Undo blocked: resolved complaints cannot be reopened.";
        return false;
    }

    if (complaints[idx].getStatus() != "In Progress" || hasConflictingLaterChange(top)) {
        errorMessage = "Undo blocked: conflicting later change exists for '" + top.complaintId + "'.";
        return false;
    }

    const auto prevComplaints = complaints;
    const auto prevEvents = historyEvents;
    const int prevNextCmp = nextComplaintNum;
    const int prevNextEvt = nextEventNum;

    if (!complaints[idx].revertToPendingForUndo(now)) {
        errorMessage = "Undo failed: invalid complaint state or timestamp.";
        return false;
    }

    undoStack.pop(top);
    addToActiveProcessing(complaints[idx]);

    historyEvents.push_back(ComplaintEvent{
        generateEventId(), top.complaintId, wardenId, "STATUS_UNDO",
        "In Progress", "Pending", reason, now
    });

    if (!saveStateWithRollback(prevComplaints, prevEvents, prevNextCmp, prevNextEvt, errorMessage)) {
        return false;
    }

    outUndoneComplaintId = top.complaintId;
    return true;
}
