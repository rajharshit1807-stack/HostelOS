#include "managers/LeaveManager.h"

#include <algorithm>
#include <cctype>

LeaveManager::LeaveManager(const std::string& dataDir)
    : leaveIdIndex(64),
      repository(dataDir),
      nextLeaveNum(1001),
      initialized(false) {
    // Pre-seed demo accounts matching RoomManager/main.cpp
    knownStudentIds.insert("STU-101");
    knownStudentIds.insert("STU-102");
    knownStudentIds.insert("STU-103");
    knownWardenIds.insert("WRD-01");
}

bool LeaveManager::isBlank(const std::string& text) {
    for (char ch : text) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

std::string LeaveManager::generateLeaveId() {
    std::string id = "LV-" + std::to_string(nextLeaveNum);
    ++nextLeaveNum;
    while (leaveIdIndex.contains(id)) {
        id = "LV-" + std::to_string(nextLeaveNum);
        ++nextLeaveNum;
    }
    return id;
}

bool LeaveManager::rebuildIndices(std::string& errorMessage) {
    leaveIdIndex.clear();
    pendingQueue.clear();

    std::vector<LeaveRequest> pendingList;
    for (std::size_t i = 0; i < requests.size(); ++i) {
        const LeaveRequest& req = requests[i];
        if (!req.isValid()) {
            errorMessage = "Invalid leave request encountered while building indices.";
            return false;
        }
        if (!isKnownStudent(req.getStudentId())) {
            errorMessage = "Leave request '" + req.getLeaveId() +
                           "' references unknown student ID '" + req.getStudentId() + "'.";
            return false;
        }
        if ((req.getStatus() == "Approved" || req.getStatus() == "Rejected") &&
            !isKnownWarden(req.getDecidedBy())) {
            errorMessage = "Leave request '" + req.getLeaveId() +
                           "' references unknown warden decision actor '" + req.getDecidedBy() + "'.";
            return false;
        }
        if (!leaveIdIndex.insert(req.getLeaveId(), i)) {
            errorMessage = "Duplicate leaveId '" + req.getLeaveId() + "' encountered.";
            return false;
        }
        if (req.getStatus() == "Pending") {
            pendingList.push_back(req);
        }
    }

    std::sort(pendingList.begin(), pendingList.end(), LeaveRequest::compareFifo);
    for (const LeaveRequest& p : pendingList) {
        pendingQueue.enqueue(p.getLeaveId(), p.getCreatedAt());
    }
    return true;
}

bool LeaveManager::hasOverlappingLeave(const std::string& studentId,
                                       std::time_t departureAt,
                                       std::time_t returnAt,
                                       const std::string& excludeLeaveId,
                                       bool onlyApproved) const {
    for (const LeaveRequest& req : requests) {
        if (req.getStudentId() != studentId) continue;
        if (!excludeLeaveId.empty() && req.getLeaveId() == excludeLeaveId) continue;
        const std::string& st = req.getStatus();
        if (onlyApproved) {
            if (st != "Approved") continue;
        } else {
            if (st != "Pending" && st != "Approved") continue;
        }
        if (req.overlapsInterval(departureAt, returnAt)) {
            return true;
        }
    }
    return false;
}

bool LeaveManager::saveStateWithRollback(const std::vector<LeaveRequest>& prevRequests,
                                         int prevNextLeaveNum,
                                         std::string& errorMessage) {
    if (!repository.saveAll(requests, nextLeaveNum, errorMessage)) {
        requests = prevRequests;
        nextLeaveNum = prevNextLeaveNum;
        std::string rebuildErr;
        rebuildIndices(rebuildErr);
        return false;
    }
    return true;
}

bool LeaveManager::initialize(std::string& errorMessage) {
    errorMessage.clear();
    std::vector<LeaveRequest> loaded;
    int loadedNext = 1001;
    if (!repository.loadAll(loaded, loadedNext, errorMessage)) {
        return false;
    }

    const std::vector<LeaveRequest> prevRequests = requests;
    const int prevNext = nextLeaveNum;

    requests.swap(loaded);
    nextLeaveNum = loadedNext;

    if (!rebuildIndices(errorMessage)) {
        requests = prevRequests;
        nextLeaveNum = prevNext;
        std::string ignored;
        rebuildIndices(ignored);
        return false;
    }

    initialized = true;
    return true;
}

bool LeaveManager::isInitialized() const { return initialized; }

void LeaveManager::registerKnownStudent(const std::string& studentId) {
    if (!isBlank(studentId)) {
        knownStudentIds.insert(studentId);
    }
}

void LeaveManager::registerKnownWarden(const std::string& wardenId) {
    if (!isBlank(wardenId)) {
        knownWardenIds.insert(wardenId);
    }
}

bool LeaveManager::isKnownStudent(const std::string& studentId) const {
    return knownStudentIds.count(studentId) > 0;
}

bool LeaveManager::isKnownWarden(const std::string& wardenId) const {
    return knownWardenIds.count(wardenId) > 0;
}

void LeaveManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

void LeaveManager::setSimulateMidCommitCrash(bool shouldCrash) {
    repository.setSimulateMidCommitCrash(shouldCrash);
}

void LeaveManager::setSimulateBackupRestoreFailure(bool shouldFail) {
    repository.setSimulateBackupRestoreFailure(shouldFail);
}

std::size_t LeaveManager::totalLeaves() const { return requests.size(); }
std::size_t LeaveManager::pendingCount() const { return pendingQueue.size(); }

bool LeaveManager::submitLeave(const std::string& studentId,
                               std::time_t departureAt,
                               std::time_t returnAt,
                               const std::string& reason,
                               std::string& outLeaveId,
                               std::string& errorMessage,
                               std::time_t now) {
    outLeaveId.clear();
    errorMessage.clear();

    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid submission timestamp.";
        return false;
    }
    if (departureAt <= 0 || returnAt <= 0 || returnAt <= departureAt) {
        errorMessage = "Invalid leave interval: departureAt must be positive and strictly before returnAt.";
        return false;
    }
    if (isBlank(reason)) {
        errorMessage = "Leave reason cannot be blank.";
        return false;
    }
    if (hasOverlappingLeave(studentId, departureAt, returnAt)) {
        errorMessage = "Overlapping pending or approved leave request already exists for student '" +
                       studentId + "'.";
        return false;
    }

    const std::vector<LeaveRequest> prevRequests = requests;
    const int prevNext = nextLeaveNum;

    const std::string newId = generateLeaveId();
    LeaveRequest req(newId, studentId, departureAt, returnAt, reason, now);
    if (!req.isValid()) {
        nextLeaveNum = prevNext;
        errorMessage = "Invalid leave request details.";
        return false;
    }

    const std::size_t newIdx = requests.size();
    requests.push_back(req);
    leaveIdIndex.insert(newId, newIdx);
    pendingQueue.enqueue(newId, req.getCreatedAt());

    if (!saveStateWithRollback(prevRequests, prevNext, errorMessage)) {
        return false;
    }

    outLeaveId = newId;
    return true;
}

bool LeaveManager::editPendingLeave(const std::string& studentId,
                                    const std::string& leaveId,
                                    std::time_t newDepartureAt,
                                    std::time_t newReturnAt,
                                    const std::string& newReason,
                                    std::string& errorMessage,
                                    std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    std::size_t idx = 0;
    if (!leaveIdIndex.find(leaveId, idx)) {
        errorMessage = "Leave request '" + leaveId + "' not found.";
        return false;
    }

    LeaveRequest& target = requests[idx];
    if (target.getStudentId() != studentId) {
        errorMessage = "Access denied: leave request '" + leaveId + "' belongs to another student.";
        return false;
    }
    if (target.getStatus() != "Pending") {
        errorMessage = "Only Pending leave requests can be edited (current status: " +
                       target.getStatus() + ").";
        return false;
    }
    if (newDepartureAt <= 0 || newReturnAt <= 0 || newReturnAt <= newDepartureAt) {
        errorMessage = "Invalid leave interval: departureAt must precede returnAt.";
        return false;
    }
    if (isBlank(newReason)) {
        errorMessage = "Leave reason cannot be blank.";
        return false;
    }
    if (now < target.getUpdatedAt()) {
        errorMessage = "Update timestamp cannot precede previous updatedAt timestamp.";
        return false;
    }
    if (hasOverlappingLeave(studentId, newDepartureAt, newReturnAt, leaveId)) {
        errorMessage = "Updated dates overlap another pending or approved leave request.";
        return false;
    }

    const std::vector<LeaveRequest> prevRequests = requests;
    const int prevNext = nextLeaveNum;

    if (!target.editPending(newDepartureAt, newReturnAt, newReason, now)) {
        errorMessage = "Failed to edit pending leave request '" + leaveId + "'.";
        return false;
    }

    // FIFO queue position depends only on createdAt + leaveId, which are preserved cleanly
    return saveStateWithRollback(prevRequests, prevNext, errorMessage);
}

bool LeaveManager::cancelLeave(const std::string& studentId,
                               const std::string& leaveId,
                               std::string& errorMessage,
                               std::time_t now,
                               const std::string& note) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    std::size_t idx = 0;
    if (!leaveIdIndex.find(leaveId, idx)) {
        errorMessage = "Leave request '" + leaveId + "' not found.";
        return false;
    }

    LeaveRequest& target = requests[idx];
    if (target.getStudentId() != studentId) {
        errorMessage = "Access denied: leave request '" + leaveId + "' belongs to another student.";
        return false;
    }
    if (target.getStatus() != "Pending") {
        errorMessage = "Only Pending leave requests can be cancelled (current status: " +
                       target.getStatus() + ").";
        return false;
    }
    if (now < target.getUpdatedAt()) {
        errorMessage = "Cancellation timestamp cannot precede previous updatedAt timestamp.";
        return false;
    }

    const std::vector<LeaveRequest> prevRequests = requests;
    const int prevNext = nextLeaveNum;

    if (!target.cancel(studentId, now, note)) {
        errorMessage = "Failed to cancel leave request '" + leaveId + "'.";
        return false;
    }
    pendingQueue.removeById(leaveId);

    return saveStateWithRollback(prevRequests, prevNext, errorMessage);
}

bool LeaveManager::decideLeave(const std::string& wardenId,
                               const std::string& leaveId,
                               bool approve,
                               const std::string& decisionNote,
                               std::string& errorMessage,
                               std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t idx = 0;
    if (!leaveIdIndex.find(leaveId, idx)) {
        errorMessage = "Leave request '" + leaveId + "' not found.";
        return false;
    }

    LeaveRequest& target = requests[idx];
    if (target.getStatus() != "Pending") {
        errorMessage = "Leave request '" + leaveId + "' has already been finalized (" +
                       target.getStatus() + ").";
        return false;
    }
    if (!approve && isBlank(decisionNote)) {
        errorMessage = "A non-blank rejection reason is required when rejecting a leave request.";
        return false;
    }
    if (now < target.getUpdatedAt()) {
        errorMessage = "Decision timestamp cannot precede previous updatedAt timestamp.";
        return false;
    }
    if (approve && hasOverlappingLeave(target.getStudentId(), target.getDepartureAt(),
                                       target.getReturnAt(), leaveId, true)) {
        errorMessage = "Cannot approve: overlaps an already approved leave for student '" +
                       target.getStudentId() + "'.";
        return false;
    }

    const std::vector<LeaveRequest> prevRequests = requests;
    const int prevNext = nextLeaveNum;

    const bool ok = approve
                        ? target.approve(wardenId, now, decisionNote)
                        : target.reject(wardenId, now, decisionNote);
    if (!ok) {
        errorMessage = "Failed to record decision for leave request '" + leaveId + "'.";
        return false;
    }
    pendingQueue.removeById(leaveId);

    return saveStateWithRollback(prevRequests, prevNext, errorMessage);
}

bool LeaveManager::getStudentLeaves(const std::string& requestingStudentId,
                                    const std::string& targetStudentId,
                                    std::vector<LeaveRequest>& outLeaves,
                                    std::string& errorMessage) const {
    outLeaves.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students may only view their own leave requests.";
        return false;
    }

    for (const LeaveRequest& req : requests) {
        if (req.getStudentId() == targetStudentId) {
            outLeaves.push_back(req);
        }
    }
    return true;
}

bool LeaveManager::findLeaveForStudent(const std::string& requestingStudentId,
                                       const std::string& leaveId,
                                       LeaveRequest& outLeave,
                                       std::string& errorMessage) const {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    std::size_t idx = 0;
    if (!leaveIdIndex.find(leaveId, idx)) {
        errorMessage = "Leave request '" + leaveId + "' not found.";
        return false;
    }
    if (requests[idx].getStudentId() != requestingStudentId) {
        errorMessage = "Access denied: leave request '" + leaveId + "' belongs to another student.";
        return false;
    }
    outLeave = requests[idx];
    return true;
}

bool LeaveManager::findLeaveForWarden(const std::string& wardenId,
                                      const std::string& leaveId,
                                      LeaveRequest& outLeave,
                                      std::string& errorMessage) const {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "LeaveManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t idx = 0;
    if (!leaveIdIndex.find(leaveId, idx)) {
        errorMessage = "Leave request '" + leaveId + "' not found.";
        return false;
    }
    outLeave = requests[idx];
    return true;
}

std::vector<LeaveRequest> LeaveManager::getPendingLeavesFifo() const {
    std::vector<LeaveRequest> result;
    const std::vector<std::string> ids = pendingQueue.getOrderedIds();
    result.reserve(ids.size());
    for (const std::string& id : ids) {
        std::size_t idx = 0;
        if (leaveIdIndex.find(id, idx)) {
            result.push_back(requests[idx]);
        }
    }
    return result;
}

std::vector<LeaveRequest> LeaveManager::getAllLeaves(const std::string& statusFilter,
                                                     std::time_t fromAt,
                                                     std::time_t toAt) const {
    std::vector<LeaveRequest> result;
    for (const LeaveRequest& req : requests) {
        if (!statusFilter.empty() && req.getStatus() != statusFilter) {
            continue;
        }
        if (fromAt > 0 && req.getReturnAt() <= fromAt) {
            continue;
        }
        if (toAt > 0 && req.getDepartureAt() >= toAt) {
            continue;
        }
        result.push_back(req);
    }
    return result;
}

std::vector<LeaveRequest> LeaveManager::getScheduledActiveLeaves(std::time_t atTimestamp) const {
    std::vector<LeaveRequest> result;
    for (const LeaveRequest& req : requests) {
        if (req.isScheduledActive(atTimestamp)) {
            result.push_back(req);
        }
    }
    return result;
}

bool LeaveManager::hasApprovedLeaveForMeal(const std::string& studentId,
                                           std::time_t mealServiceTime,
                                           std::time_t asOfCutoff) const {
    if (!initialized || mealServiceTime <= 0) {
        return false;
    }
    for (const LeaveRequest& req : requests) {
        if (req.getStudentId() != studentId) continue;
        if (req.getStatus() != "Approved") continue;
        // Cutoff check is strictly before cutoff (< asOfCutoff), matching meal preference rules
        if (asOfCutoff > 0 && (req.getDecidedAt() <= 0 || req.getDecidedAt() >= asOfCutoff)) {
            continue;
        }
        if (req.coversMealServiceTime(mealServiceTime)) {
            return true;
        }
    }
    return false;
}
