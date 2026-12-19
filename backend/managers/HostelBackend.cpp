#include "managers/HostelBackend.h"

#include <cctype>

HostelBackend::HostelBackend(const std::string& dataDir)
    : authMgr(dataDir),
      complaintMgr(dataDir),
      roomMgr(dataDir),
      leaveMgr(dataDir),
      messMgr(dataDir),
      routeMgr(dataDir),
      initialized(false) {}

int HostelBackend::classifyErrorStatus(const std::string& errorMessage, int fallbackStatus) {
    if (errorMessage.find("not found") != std::string::npos ||
        errorMessage.find("Not found") != std::string::npos) {
        return 404;
    }
    if (errorMessage.find("Unauthorized") != std::string::npos ||
        errorMessage.find("Access denied") != std::string::npos ||
        errorMessage.find("restricted") != std::string::npos ||
        errorMessage.find("disabled until") != std::string::npos) {
        return 403;
    }
    if (errorMessage.find("already") != std::string::npos ||
        errorMessage.find("Duplicate") != std::string::npos ||
        errorMessage.find("Overlap") != std::string::npos ||
        errorMessage.find("full") != std::string::npos ||
        errorMessage.find("occupied") != std::string::npos) {
        return 409;
    }
    if (errorMessage.find("unresolved") != std::string::npos ||
        errorMessage.find("Failed") != std::string::npos) {
        return 500;
    }
    return fallbackStatus;
}

std::string HostelBackend::extractBlockPrefix(const std::string& roomDisplay) {
    std::size_t sep = roomDisplay.find(" - ");
    if (sep == std::string::npos) {
        return roomDisplay;
    }
    return roomDisplay.substr(0, sep);
}

BackendStatus HostelBackend::requireAuthenticated(const std::string& token,
                                                  const std::string& requiredRole,
                                                  AuthSession& outSession,
                                                  std::time_t now) const {
    if (!initialized) {
        return {false, 500, "Backend is not initialized."};
    }
    std::string err;
    if (!authMgr.validateSession(token, outSession, err, now)) {
        return {false, 401, err};
    }
    if (!requiredRole.empty() && outSession.role != requiredRole) {
        return {false, 403, "Forbidden: requires " + requiredRole + " role."};
    }
    if (outSession.role == "Student" && !authMgr.isApprovedActiveStudent(outSession.studentId)) {
        return {false, 403, "Forbidden: student account is not approved and active."};
    }
    if (outSession.role == "Warden" && !authMgr.isApprovedActiveWarden(outSession.userId)) {
        return {false, 403, "Forbidden: warden account is not approved and active."};
    }
    return {true, 200, ""};
}

bool HostelBackend::initialize(std::string& errorMessage, std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    errorMessage.clear();
    if (!authMgr.initialize(errorMessage)) return false;

    // Sync persisted Students & Wardens BEFORE downstream repositories rebuild historical indices
    authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);

    if (!complaintMgr.initialize(errorMessage)) return false;
    if (!roomMgr.initialize(errorMessage)) return false;
    if (!leaveMgr.initialize(errorMessage)) return false;
    if (!routeMgr.initialize(errorMessage)) return false;
    if (!messMgr.initialize(roomMgr, leaveMgr, errorMessage, now)) return false;

    // Reserve all pre-existing IDs referenced in legacy operational CSVs so new accounts never collide
    std::vector<std::string> legacyStudentIds;
    std::vector<std::string> legacyWardenIds;
    for (const Complaint& c : complaintMgr.getAllComplaints()) {
        if (!c.getStudentId().empty()) legacyStudentIds.push_back(c.getStudentId());
    }
    for (const ComplaintEvent& ev : complaintMgr.getAllHistory()) {
        if (ev.actorId.rfind("WRD-", 0) == 0) {
            legacyWardenIds.push_back(ev.actorId);
        } else if (ev.actorId.rfind("STU-", 0) == 0) {
            legacyStudentIds.push_back(ev.actorId);
        }
    }
    for (const RoomAllocation& a : roomMgr.getAllAllocations()) {
        if (!a.getStudentId().empty()) legacyStudentIds.push_back(a.getStudentId());
    }
    for (const RoomTransferRequest& t : roomMgr.getAllTransfers()) {
        if (!t.getStudentId().empty()) legacyStudentIds.push_back(t.getStudentId());
        if (!t.getDecidedBy().empty()) legacyWardenIds.push_back(t.getDecidedBy());
    }
    for (const LeaveRequest& l : leaveMgr.getAllLeaves()) {
        if (!l.getStudentId().empty()) legacyStudentIds.push_back(l.getStudentId());
        if (!l.getDecidedBy().empty() && l.getStatus() != "Cancelled") {
            legacyWardenIds.push_back(l.getDecidedBy());
        }
    }
    for (const std::string& sid : messMgr.getReferencedStudentIds()) {
        legacyStudentIds.push_back(sid);
    }
    authMgr.reserveLegacyIds(legacyStudentIds, legacyWardenIds);

    initialized = true;
    return true;
}

int HostelBackend::getMessTimezoneOffsetMinutes() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return messMgr.getTzOffsetMinutes();
}

void HostelBackend::setRoomFaultInjectionForTesting(bool writeFail, bool midCommitCrash) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    roomMgr.setSimulateWriteFailure(writeFail);
    roomMgr.setSimulateMidCommitCrash(midCommitCrash);
}

void HostelBackend::setAuthFaultInjectionForTesting(bool writeFail) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    authMgr.setSimulateWriteFailure(writeFail);
}

void HostelBackend::setMessFaultInjectionForTesting(bool writeFail, bool midCommitCrash) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    messMgr.setSimulateWriteFailure(writeFail);
    messMgr.setSimulateMidCommitCrash(midCommitCrash);
}

bool HostelBackend::isInitialized() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return initialized;
}

// ================= 1. AUTHENTICATION & USER MANAGEMENT =================

bool HostelBackend::canRegisterInitialWarden() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return authMgr.canRegisterInitialWarden();
}

BackendStatus HostelBackend::registerInitialWarden(const std::string& name,
                                                   const std::string& password,
                                                   std::string& outWardenId,
                                                   std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (!initialized) return {false, 500, "Backend is not initialized."};
    std::string err;
    if (!authMgr.registerInitialWarden(name, password, outWardenId, err, now)) {
        return {false, classifyErrorStatus(err, 403), err};
    }
    authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);
    return {true, 201, "Initial Warden registered cleanly."};
}

BackendStatus HostelBackend::createWarden(const std::string& token,
                                          const std::string& name,
                                          const std::string& password,
                                          std::string& outWardenId,
                                          std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!authMgr.createWardenAccount(session.userId, name, password, outWardenId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);
    return {true, 201, "Warden account created."};
}

BackendStatus HostelBackend::registerStudent(const std::string& name,
                                             const std::string& rollNumber,
                                             const std::string& password,
                                             const std::string& preferredRoomId,
                                             std::string& outUserId,
                                             std::string& outStudentId,
                                             std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (!initialized) return {false, 500, "Backend is not initialized."};
    if (!preferredRoomId.empty()) {
        Room preferred;
        if (!roomMgr.findRoomForWarden(preferredRoomId, preferred) || !preferred.isActive()) {
            return {false, 400, "Preferred room '" + preferredRoomId + "' does not exist or is inactive."};
        }
    }
    std::string err;
    if (!authMgr.registerStudent(name, rollNumber, password, preferredRoomId,
                                 outUserId, outStudentId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Registration submitted and pending Warden approval."};
}

BackendStatus HostelBackend::login(const std::string& identifier,
                                   const std::string& password,
                                   AuthSession& outSession,
                                   std::time_t now,
                                   std::time_t ttlSeconds) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (!initialized) return {false, 500, "Backend is not initialized."};
    std::string err;
    if (!authMgr.login(identifier, password, outSession, err, now, ttlSeconds)) {
        if (err.find("Too many failed login") != std::string::npos) {
            return {false, 429, err};
        }
        if (err.find("deactivated") != std::string::npos ||
            err.find("pending") != std::string::npos ||
            err.find("rejected") != std::string::npos) {
            return {false, 403, err};
        }
        if (err.find("verification error") != std::string::npos ||
            err.find("Failed") != std::string::npos) {
            return {false, 500, err};
        }
        return {false, 401, err};
    }
    return {true, 200, "Login successful."};
}

BackendStatus HostelBackend::logout(const std::string& token) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (!initialized) return {false, 500, "Backend is not initialized."};
    std::string err;
    if (!authMgr.logout(token, err)) {
        return {false, 401, err};
    }
    return {true, 200, "Logged out."};
}

BackendStatus HostelBackend::validateSession(const std::string& token,
                                             AuthSession& outSession,
                                             std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return requireAuthenticated(token, "", outSession, now);
}

BackendStatus HostelBackend::getOwnProfile(const std::string& token,
                                           PublicUserView& outUser,
                                           StudentProfile& outStudent,
                                           bool& outHasStudent,
                                           std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!authMgr.getOwnProfile(session.userId, outUser, outStudent, outHasStudent, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::updateOwnName(const std::string& token,
                                           const std::string& newName,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!authMgr.updateOwnName(session.userId, newName, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Profile name updated."};
}

BackendStatus HostelBackend::changePassword(const std::string& token,
                                            const std::string& currentPassword,
                                            const std::string& newPassword,
                                            std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!authMgr.changePassword(session.userId, currentPassword, newPassword, err)) {
        int code = (err.find("incorrect") != std::string::npos) ? 401 : classifyErrorStatus(err);
        return {false, code, err};
    }
    return {true, 200, "Password updated."};
}

BackendStatus HostelBackend::reviewStudentRegistration(const std::string& token,
                                                       const std::string& studentId,
                                                       bool approve,
                                                       const std::string& allocateRoomId,
                                                       std::string& outAllocationId,
                                                       std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outAllocationId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    // Pre-validate student pending state and optional target room before mutating any repository
    if (approve && !allocateRoomId.empty()) {
        StudentProfile sp;
        PublicUserView pub;
        if (!authMgr.findStudentByStudentId(studentId, sp, pub)) {
            return {false, 404, "Student ID '" + studentId + "' not found."};
        }
        if (pub.approvalStatus != "Pending") {
            return {false, 409, "Student '" + studentId + "' registration is already finalized (" +
                                pub.approvalStatus + ")."};
        }
        if (roomMgr.hasActiveAllocation(studentId)) {
            return {false, 409, "Student '" + studentId + "' already has an active room allocation."};
        }

        Room targetRoom;
        HostelBlock targetBlock;
        if (!roomMgr.findRoomForWarden(allocateRoomId, targetRoom)) {
            return {false, 404, "Requested room '" + allocateRoomId + "' not found."};
        }
        if (!targetRoom.isActive() ||
            !roomMgr.findBlockById(targetRoom.getBlockId(), targetBlock) ||
            !targetBlock.isActive()) {
            return {false, 400, "Requested room or its hostel block is inactive."};
        }
        if (targetRoom.getAvailableBeds() <= 0) {
            return {false, 409, "Requested room '" + allocateRoomId + "' is already full."};
        }

        // Allocate room FIRST so a room write failure or mid-commit crash leaves student safely Pending
        std::string err;
        roomMgr.registerKnownWarden(session.userId);
        roomMgr.registerKnownStudent(studentId);
        if (!roomMgr.allocateStudent(session.userId, studentId, allocateRoomId, outAllocationId, err, now)) {
            outAllocationId.clear();
            return {false, classifyErrorStatus(err, 500),
                    "Paired room allocation failed; student remains Pending: " + err};
        }

        if (!authMgr.reviewStudentRegistration(session.userId, studentId, true, err)) {
            outAllocationId.clear();
            std::string rbErr;
            if (!roomMgr.removeStudentFromRoom(session.userId, studentId, rbErr, now)) {
                return {false, 500, "Student approval failed (" + err +
                                    ") AND room allocation compensation failed (" + rbErr + ")."};
            }
            return {false, classifyErrorStatus(err, 500),
                    "Room allocation was compensated because student approval failed: " + err};
        }

        authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);
        return {true, 200, "Student approved cleanly."};
    }

    std::string err;
    if (!authMgr.reviewStudentRegistration(session.userId, studentId, approve, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    if (approve) {
        authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);
    }
    return {true, 200, approve ? "Student approved cleanly." : "Student registration rejected."};
}

BackendStatus HostelBackend::setUserActive(const std::string& token,
                                           const std::string& targetUserId,
                                           bool active,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!authMgr.setUserActive(session.userId, targetUserId, active, &roomMgr, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, active ? "User activated." : "User deactivated."};
}

BackendStatus HostelBackend::getPendingStudents(const std::string& token,
                                                std::vector<StudentProfile>& outProfiles,
                                                std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outProfiles.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outProfiles = authMgr.getPendingStudentProfiles();
    return {true, 200, ""};
}

BackendStatus HostelBackend::getAllStudents(const std::string& token,
                                            std::vector<StudentProfile>& outProfiles,
                                            std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outProfiles.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outProfiles = authMgr.getAllStudentProfiles();
    return {true, 200, ""};
}

BackendStatus HostelBackend::getAllUsers(const std::string& token,
                                         std::vector<PublicUserView>& outUsers,
                                         std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outUsers.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outUsers = authMgr.getAllPublicUsers();
    return {true, 200, ""};
}

// ================= 2. COMPLAINT MANAGEMENT =================

BackendStatus HostelBackend::submitComplaint(const std::string& token,
                                             const std::string& category,
                                             const std::string& issue,
                                             const std::string& description,
                                             std::string& outComplaintId,
                                             std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outComplaintId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string activeRoomDisp, roomId;
    if (!roomMgr.getStudentActiveRoomDisplay(session.studentId, activeRoomDisp, roomId)) {
        return {false, 403, "Approved students must have an active room allocation before submitting a room complaint."};
    }

    std::string err;
    if (!complaintMgr.registerComplaint(session.studentId, activeRoomDisp, category, issue,
                                        description, outComplaintId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Complaint registered."};
}

BackendStatus HostelBackend::getOwnComplaints(const std::string& token,
                                              std::vector<Complaint>& outComplaints,
                                              std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outComplaints.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    outComplaints = complaintMgr.getStudentComplaints(session.studentId);
    return {true, 200, ""};
}

BackendStatus HostelBackend::findOwnComplaint(const std::string& token,
                                              const std::string& complaintId,
                                              Complaint& outComplaint,
                                              std::vector<ComplaintEvent>& outHistory,
                                              std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outHistory.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!complaintMgr.findComplaintForStudent(complaintId, session.studentId, outComplaint, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    complaintMgr.getComplaintHistoryForStudent(complaintId, session.studentId, outHistory, err);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getAllComplaints(const std::string& token,
                                              std::vector<Complaint>& outComplaints,
                                              std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outComplaints.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outComplaints = complaintMgr.getAllComplaints();
    return {true, 200, ""};
}

BackendStatus HostelBackend::getPrioritizedComplaints(const std::string& token,
                                                      std::vector<Complaint>& outPending,
                                                      std::vector<Complaint>& outInProgress,
                                                      std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outPending.clear();
    outInProgress.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outPending = complaintMgr.getPrioritizedPendingComplaints();
    outInProgress = complaintMgr.getInProgressComplaints();
    return {true, 200, ""};
}

BackendStatus HostelBackend::findComplaintForWarden(const std::string& token,
                                                    const std::string& complaintId,
                                                    Complaint& outComplaint,
                                                    std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    if (!complaintMgr.findComplaintForWarden(complaintId, outComplaint)) {
        return {false, 404, "Complaint ID '" + complaintId + "' not found."};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::filterComplaints(const std::string& token,
                                              const std::string& category,
                                              const std::string& priority,
                                              const std::string& status,
                                              const std::string& deadlineState,
                                              std::vector<Complaint>& outComplaints,
                                              std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outComplaints.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outComplaints = complaintMgr.filterComplaints(category, priority, status, deadlineState, now);
    return {true, 200, ""};
}

BackendStatus HostelBackend::updateComplaintStatus(const std::string& token,
                                                   const std::string& complaintId,
                                                   const std::string& newStatus,
                                                   const std::string& notes,
                                                   std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!complaintMgr.updateComplaintStatus(session.userId, complaintId, newStatus, notes, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Complaint status updated."};
}

BackendStatus HostelBackend::overrideComplaintPriority(const std::string& token,
                                                       const std::string& complaintId,
                                                       const std::string& newPriority,
                                                       const std::string& reason,
                                                       std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!complaintMgr.overrideComplaintPriority(session.userId, complaintId, newPriority, reason, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Complaint priority updated."};
}

BackendStatus HostelBackend::undoComplaintStatusChange(const std::string& token,
                                                       const std::string& reason,
                                                       std::string& outUndoneId,
                                                       std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outUndoneId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!complaintMgr.undoLastStatusChange(session.userId, reason, outUndoneId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Undid last status transition."};
}

BackendStatus HostelBackend::getComplaintHistory(const std::string& token,
                                                 const std::string& complaintIdFilter,
                                                 std::vector<ComplaintEvent>& outEvents,
                                                 std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outEvents.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outEvents = complaintIdFilter.empty()
                    ? complaintMgr.getAllHistory()
                    : complaintMgr.getComplaintHistory(complaintIdFilter);
    return {true, 200, ""};
}

// ================= 3. ROOM MANAGEMENT =================

BackendStatus HostelBackend::getPublicRooms(const std::string& token,
                                            bool onlyAvailable,
                                            const std::string& blockFilter,
                                            const std::string& roomNumberFilter,
                                            int minCapacity,
                                            std::vector<RoomAvailabilityView>& outRooms,
                                            std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outRooms.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    outRooms = roomMgr.getPublicRooms(onlyAvailable, blockFilter, roomNumberFilter, minCapacity);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getOwnActiveRoomDisplay(const std::string& token,
                                                     bool& outHasRoom,
                                                     std::string& outDisplay,
                                                     std::string& outRoomId,
                                                     std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outHasRoom = false;
    outDisplay.clear();
    outRoomId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    outHasRoom = roomMgr.getStudentActiveRoomDisplay(session.studentId, outDisplay, outRoomId);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getOwnActiveRoomBlockNodeId(const std::string& token,
                                                         std::string& outBlockNodeId,
                                                         std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outBlockNodeId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string display, roomId;
    if (!roomMgr.getStudentActiveRoomDisplay(session.studentId, display, roomId) || roomId.empty()) {
        return {true, 200, ""};
    }
    Room room;
    if (!roomMgr.findRoomForWarden(roomId, room)) {
        return {true, 200, ""};
    }
    HostelBlock block;
    if (roomMgr.findBlockById(room.getBlockId(), block)) {
        outBlockNodeId = block.getNodeId();
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::getOwnRoomHistory(const std::string& token,
                                               std::vector<RoomAllocation>& outAllocations,
                                               std::vector<RoomTransferRequest>& outTransfers,
                                               std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outAllocations.clear();
    outTransfers.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.getStudentAllocationHistory(session.studentId, session.studentId, outAllocations, err) ||
        !roomMgr.getStudentTransferHistory(session.studentId, session.studentId, outTransfers, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::requestRoomTransfer(const std::string& token,
                                                 const std::string& toRoomId,
                                                 const std::string& reason,
                                                 std::string& outTransferId,
                                                 std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outTransferId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.requestTransfer(session.studentId, toRoomId, reason, outTransferId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Transfer request submitted."};
}

BackendStatus HostelBackend::createBlock(const std::string& token,
                                         const std::string& blockName,
                                         std::string& outBlockId,
                                         std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outBlockId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.createBlock(session.userId, blockName, outBlockId, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Hostel block created."};
}

BackendStatus HostelBackend::linkBlockToCampusNode(const std::string& token,
                                                   const std::string& blockId,
                                                   const std::string& nodeId,
                                                   std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    if (!nodeId.empty() && !routeMgr.hasNodeInternal(nodeId)) {
        return {false, 404, "Campus node '" + nodeId + "' not found."};
    }
    std::string err;
    if (!roomMgr.setBlockNodeId(session.userId, blockId, nodeId, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, nodeId.empty() ? "Block campus node link cleared." : "Block linked to campus node."};
}

BackendStatus HostelBackend::setBlockActive(const std::string& token,
                                            const std::string& blockId,
                                            bool active,
                                            std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.setBlockActive(session.userId, blockId, active, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Block status updated."};
}

BackendStatus HostelBackend::createRoom(const std::string& token,
                                        const std::string& blockId,
                                        const std::string& roomNumber,
                                        int capacity,
                                        std::string& outRoomId,
                                        std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outRoomId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.createRoom(session.userId, blockId, roomNumber, capacity, outRoomId, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Room created."};
}

BackendStatus HostelBackend::updateRoomCapacity(const std::string& token,
                                                const std::string& roomId,
                                                int newCapacity,
                                                std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.updateRoomCapacity(session.userId, roomId, newCapacity, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Room capacity updated."};
}

BackendStatus HostelBackend::updateRoomNumber(const std::string& token,
                                              const std::string& roomId,
                                              const std::string& newRoomNumber,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.updateRoomNumber(session.userId, roomId, newRoomNumber, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Room number updated."};
}

BackendStatus HostelBackend::setRoomActive(const std::string& token,
                                           const std::string& roomId,
                                           bool active,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.setRoomActive(session.userId, roomId, active, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Room status updated."};
}

BackendStatus HostelBackend::allocateStudent(const std::string& token,
                                             const std::string& studentId,
                                             const std::string& roomId,
                                             std::string& outAllocationId,
                                             std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outAllocationId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    if (!authMgr.isApprovedActiveStudent(studentId)) {
        return {false, 400, "Student '" + studentId + "' is not an approved active account."};
    }
    authMgr.syncUsersToManagers(&roomMgr, &leaveMgr, &messMgr, &routeMgr);

    std::string err;
    if (!roomMgr.allocateStudent(session.userId, studentId, roomId, outAllocationId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Student allocated to room."};
}

BackendStatus HostelBackend::vacateStudent(const std::string& token,
                                           const std::string& studentId,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.removeStudentFromRoom(session.userId, studentId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Student vacated from room."};
}

BackendStatus HostelBackend::decideTransfer(const std::string& token,
                                            const std::string& transferId,
                                            bool approve,
                                            const std::string& note,
                                            std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!roomMgr.decideTransfer(session.userId, transferId, approve, note, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, approve ? "Transfer approved." : "Transfer rejected."};
}

BackendStatus HostelBackend::getAllBlocks(const std::string& token,
                                          std::vector<HostelBlock>& outBlocks,
                                          std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outBlocks.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outBlocks = roomMgr.getAllBlocks();
    return {true, 200, ""};
}

BackendStatus HostelBackend::getAllRoomsForWarden(const std::string& token,
                                                  bool onlyAvailable,
                                                  const std::string& blockFilter,
                                                  const std::string& roomNumberFilter,
                                                  int minCapacity,
                                                  std::vector<Room>& outRooms,
                                                  std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outRooms.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outRooms = roomMgr.getAllRoomsForWarden(onlyAvailable, blockFilter, roomNumberFilter, minCapacity);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getPendingTransfers(const std::string& token,
                                                 std::vector<RoomTransferRequest>& outTransfers,
                                                 std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outTransfers.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outTransfers = roomMgr.getPendingTransfersFifo();
    return {true, 200, ""};
}

BackendStatus HostelBackend::getRoomAuditHistory(const std::string& token,
                                                 std::vector<RoomAllocation>& outAllocations,
                                                 std::vector<RoomTransferRequest>& outTransfers,
                                                 std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outAllocations.clear();
    outTransfers.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outAllocations = roomMgr.getAllAllocations();
    outTransfers = roomMgr.getAllTransfers();
    return {true, 200, ""};
}

// ================= 4. MESS MANAGEMENT =================

BackendStatus HostelBackend::getWeeklyMenu(const std::string& token,
                                           const std::string& weekdayFilter,
                                           std::vector<MessMenuEntry>& outMenu,
                                           std::vector<MealDeadline>& outDeadlines,
                                           std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outMenu.clear();
    outDeadlines.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    outMenu = messMgr.getWeeklyMenu(weekdayFilter);
    outDeadlines = messMgr.getAllDeadlines();
    return {true, 200, ""};
}

BackendStatus HostelBackend::optOutMeal(const std::string& token,
                                        const std::string& mealDate,
                                        const std::string& meal,
                                        std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!messMgr.optOutMeal(session.studentId, mealDate, meal, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Opt-out saved."};
}

BackendStatus HostelBackend::cancelMealOptOut(const std::string& token,
                                              const std::string& mealDate,
                                              const std::string& meal,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!messMgr.cancelOptOut(session.studentId, mealDate, meal, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Opt-out cancelled."};
}

BackendStatus HostelBackend::getOwnMealPreferences(const std::string& token,
                                                   std::vector<MealPreference>& outPrefs,
                                                   std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outPrefs.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!messMgr.getStudentPreferences(session.studentId, session.studentId, outPrefs, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::updateMenuEntry(const std::string& token,
                                             const std::string& weekday,
                                             const std::string& meal,
                                             const std::string& menuText,
                                             bool enabled,
                                             std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!messMgr.updateMenuEntry(session.userId, weekday, meal, menuText, enabled,
                                 roomMgr, leaveMgr, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Menu entry updated."};
}

BackendStatus HostelBackend::updateMealDeadline(const std::string& token,
                                                const std::string& meal,
                                                const std::string& cutoffTime,
                                                int dayOffset,
                                                const std::string& serviceTime,
                                                std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!messMgr.updateMealDeadline(session.userId, meal, cutoffTime, dayOffset, serviceTime,
                                    roomMgr, leaveMgr, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Meal deadline updated."};
}

BackendStatus HostelBackend::getMealDemandSummary(const std::string& token,
                                                  const std::string& mealDate,
                                                  const std::string& meal,
                                                  MealDemandSummary& outSummary,
                                                  std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string finErr;
    if (!messMgr.finalizeDueMealCounts(now, roomMgr, leaveMgr, finErr)) {
        return {false, classifyErrorStatus(finErr, 500),
                "Failed to finalize due meal counts: " + finErr};
    }
    std::string err;
    if (!messMgr.getMealDemandSummary(mealDate, meal, roomMgr, leaveMgr, outSummary, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::getFinalizedMealCounts(const std::string& token,
                                                    const std::string& fromDate,
                                                    const std::string& toDate,
                                                    const std::string& mealFilter,
                                                    std::vector<MealCountRecord>& outCounts,
                                                    std::string& outCsvExport,
                                                    std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCounts.clear();
    outCsvExport.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string finErr;
    if (!messMgr.finalizeDueMealCounts(now, roomMgr, leaveMgr, finErr)) {
        return {false, classifyErrorStatus(finErr, 500),
                "Failed to finalize due meal counts: " + finErr};
    }
    outCounts = messMgr.getFinalizedCounts(fromDate, toDate, mealFilter);
    outCsvExport = messMgr.exportFinalizedCountsReportCsv(fromDate, toDate, mealFilter);
    return {true, 200, ""};
}

// ================= 5. LEAVE MANAGEMENT =================

BackendStatus HostelBackend::submitLeave(const std::string& token,
                                         std::time_t departureAt,
                                         std::time_t returnAt,
                                         const std::string& reason,
                                         std::string& outLeaveId,
                                         std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outLeaveId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.submitLeave(session.studentId, departureAt, returnAt, reason, outLeaveId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Leave request submitted."};
}

BackendStatus HostelBackend::editPendingLeave(const std::string& token,
                                              const std::string& leaveId,
                                              std::time_t newDep,
                                              std::time_t newRet,
                                              const std::string& newReason,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.editPendingLeave(session.studentId, leaveId, newDep, newRet, newReason, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Pending leave updated."};
}

BackendStatus HostelBackend::cancelLeave(const std::string& token,
                                         const std::string& leaveId,
                                         std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.cancelLeave(session.studentId, leaveId, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Leave cancelled."};
}

BackendStatus HostelBackend::getOwnLeaves(const std::string& token,
                                          std::vector<LeaveRequest>& outLeaves,
                                          std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outLeaves.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.getStudentLeaves(session.studentId, session.studentId, outLeaves, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::findOwnLeave(const std::string& token,
                                          const std::string& leaveId,
                                          LeaveRequest& outLeave,
                                          std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Student", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.findLeaveForStudent(session.studentId, leaveId, outLeave, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::getPendingLeavesFifo(const std::string& token,
                                                  std::vector<LeaveRequest>& outLeaves,
                                                  std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outLeaves.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outLeaves = leaveMgr.getPendingLeavesFifo();
    return {true, 200, ""};
}

BackendStatus HostelBackend::decideLeave(const std::string& token,
                                         const std::string& leaveId,
                                         bool approve,
                                         const std::string& note,
                                         std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!leaveMgr.decideLeave(session.userId, leaveId, approve, note, err, now)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, approve ? "Leave approved." : "Leave rejected."};
}

BackendStatus HostelBackend::getAllLeaves(const std::string& token,
                                          const std::string& statusFilter,
                                          std::vector<LeaveRequest>& outLeaves,
                                          std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outLeaves.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outLeaves = leaveMgr.getAllLeaves(statusFilter);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getScheduledActiveLeaves(const std::string& token,
                                                      std::vector<LeaveRequest>& outLeaves,
                                                      std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outLeaves.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outLeaves = leaveMgr.getScheduledActiveLeaves(now);
    return {true, 200, ""};
}

// ================= 6. CAMPUS ROUTE OPTIMIZATION (READ: AUTHENTICATED; WRITE/COMPLAINT: WARDEN ONLY) =================

BackendStatus HostelBackend::addCampusNode(const std::string& token,
                                           const std::string& name,
                                           const std::string& type,
                                           std::string& outNodeId,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outNodeId.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.addNode(session.userId, name, type, outNodeId, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Campus node added."};
}

BackendStatus HostelBackend::updateCampusNode(const std::string& token,
                                              const std::string& nodeId,
                                              const std::string& newName,
                                              const std::string& newType,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.updateNode(session.userId, nodeId, newName, newType, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Campus node updated."};
}

BackendStatus HostelBackend::removeCampusNode(const std::string& token,
                                              const std::string& nodeId,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.removeNode(session.userId, nodeId, &roomMgr, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Campus node removed."};
}

BackendStatus HostelBackend::addCampusEdge(const std::string& token,
                                           const std::string& fromNodeId,
                                           const std::string& toNodeId,
                                           long long distanceMetres,
                                           std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.addEdge(session.userId, fromNodeId, toNodeId, distanceMetres, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 201, "Campus connection added."};
}

BackendStatus HostelBackend::updateCampusEdge(const std::string& token,
                                              const std::string& fromNodeId,
                                              const std::string& toNodeId,
                                              long long newDistanceMetres,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.updateEdge(session.userId, fromNodeId, toNodeId, newDistanceMetres, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Campus connection updated."};
}

BackendStatus HostelBackend::removeCampusEdge(const std::string& token,
                                              const std::string& fromNodeId,
                                              const std::string& toNodeId,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.removeEdge(session.userId, fromNodeId, toNodeId, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, "Campus connection removed."};
}

BackendStatus HostelBackend::getCampusGraph(const std::string& token,
                                            std::vector<CampusNode>& outNodes,
                                            std::vector<CampusEdge>& outEdges,
                                            std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outNodes.clear();
    outEdges.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    std::string err;
    if (!routeMgr.getPublicNodes(outNodes, err) ||
        !routeMgr.getPublicEdges(outEdges, err)) {
        return {false, classifyErrorStatus(err), err};
    }
    return {true, 200, ""};
}

BackendStatus HostelBackend::findShortestRoute(const std::string& token,
                                               const std::string& sourceNodeId,
                                               const std::string& destinationNodeId,
                                               ShortestPathResult& outRoute,
                                               std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outRoute = ShortestPathResult{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "", session, now);
    if (!authSt.ok) return authSt;

    outRoute = routeMgr.findPublicShortestRoute(sourceNodeId, destinationNodeId);
    if (!outRoute.success) {
        return {false, classifyErrorStatus(outRoute.errorMessage), outRoute.errorMessage};
    }
    return {true, 200, outRoute.reachable ? "Route found." : outRoute.errorMessage};
}

BackendStatus HostelBackend::findRouteToComplaintBlock(const std::string& token,
                                                       const std::string& sourceNodeId,
                                                       const std::string& complaintId,
                                                       ShortestPathResult& outRoute,
                                                       std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outRoute = ShortestPathResult{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    Complaint cmp;
    if (!complaintMgr.findComplaintForWarden(complaintId, cmp)) {
        return {false, 404, "Complaint ID '" + complaintId + "' not found."};
    }

    const std::string blockPrefix = extractBlockPrefix(cmp.getRoomNumber());
    auto normalizeLower = [](const std::string& s) {
        std::string res;
        for (char ch : s) {
            res += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return res;
    };

    std::string targetBlockId;
    const std::vector<HostelBlock> allBlocks = roomMgr.getAllBlocks();
    for (const HostelBlock& b : allBlocks) {
        if (normalizeLower(b.getName()) == normalizeLower(blockPrefix)) {
            targetBlockId = b.getBlockId();
            break;
        }
    }

    if (targetBlockId.empty()) {
        std::string disp, rId;
        Room rm;
        if (roomMgr.getStudentActiveRoomDisplay(cmp.getStudentId(), disp, rId) &&
            roomMgr.findRoomForWarden(rId, rm)) {
            targetBlockId = rm.getBlockId();
        }
    }

    if (targetBlockId.empty()) {
        return {false, 404, "Could not resolve a hostel block for complaint '" + complaintId +
                            "' (room snapshot: '" + cmp.getRoomNumber() + "')."};
    }

    outRoute = routeMgr.findRouteToBlock(session.userId, sourceNodeId, targetBlockId, roomMgr);
    if (!outRoute.success) {
        return {false, classifyErrorStatus(outRoute.errorMessage), outRoute.errorMessage};
    }
    return {true, 200, outRoute.reachable ? "Route to complaint block found." : outRoute.errorMessage};
}

// ================= 7. ANALYTICS & REPORTING (WARDEN ONLY) =================

BackendStatus HostelBackend::getHostelOverview(const std::string& token,
                                                 HostelOverview& outOverview,
                                                 std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outOverview = HostelOverview{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string finErr;
    if (!messMgr.finalizeDueMealCounts(now, roomMgr, leaveMgr, finErr)) {
        return {false, classifyErrorStatus(finErr, 500),
                "Failed to finalize due meal counts: " + finErr};
    }
    outOverview = analyticsMgr.computeHostelOverview(authMgr, complaintMgr, roomMgr,
                                                     messMgr, leaveMgr, now);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getComplaintAnalytics(const std::string& token,
                                                   std::time_t fromAt,
                                                   std::time_t toAt,
                                                   const std::string& categoryFilter,
                                                   const std::string& priorityFilter,
                                                   const std::string& blockFilter,
                                                   ComplaintAnalytics& outStats,
                                                   std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outStats = ComplaintAnalytics{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outStats = analyticsMgr.computeComplaintAnalytics(complaintMgr, now, fromAt, toAt,
                                                      categoryFilter, priorityFilter, blockFilter);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getRoomAnalytics(const std::string& token,
                                              RoomAnalytics& outStats,
                                              std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outStats = RoomAnalytics{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outStats = analyticsMgr.computeRoomAnalytics(roomMgr, now);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getMessAnalytics(const std::string& token,
                                              const std::string& fromDate,
                                              const std::string& toDate,
                                              MessAnalytics& outStats,
                                              std::time_t now) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outStats = MessAnalytics{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    std::string finErr;
    if (!messMgr.finalizeDueMealCounts(now, roomMgr, leaveMgr, finErr)) {
        return {false, classifyErrorStatus(finErr, 500),
                "Failed to finalize due meal counts: " + finErr};
    }
    outStats = analyticsMgr.computeMessAnalytics(messMgr, roomMgr, leaveMgr, fromDate, toDate, now);
    return {true, 200, ""};
}

BackendStatus HostelBackend::getLeaveAnalytics(const std::string& token,
                                               std::time_t fromAt,
                                               std::time_t toAt,
                                               LeaveAnalytics& outStats,
                                               std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outStats = LeaveAnalytics{};
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outStats = analyticsMgr.computeLeaveAnalytics(leaveMgr, now, fromAt, toAt);
    return {true, 200, ""};
}

BackendStatus HostelBackend::exportHostelOverviewCsv(const std::string& token,
                                                     const HostelOverview& overview,
                                                     std::string& outCsv,
                                                     std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCsv.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outCsv = analyticsMgr.exportHostelOverviewCsv(overview);
    return {true, 200, ""};
}

BackendStatus HostelBackend::exportComplaintAnalyticsCsv(const std::string& token,
                                                         const ComplaintAnalytics& stats,
                                                         std::string& outCsv,
                                                         std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCsv.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outCsv = analyticsMgr.exportComplaintAnalyticsCsv(stats);
    return {true, 200, ""};
}

BackendStatus HostelBackend::exportRoomAnalyticsCsv(const std::string& token,
                                                    const RoomAnalytics& stats,
                                                    std::string& outCsv,
                                                    std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCsv.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outCsv = analyticsMgr.exportRoomAnalyticsCsv(stats);
    return {true, 200, ""};
}

BackendStatus HostelBackend::exportMessAnalyticsCsv(const std::string& token,
                                                    const MessAnalytics& stats,
                                                    std::string& outCsv,
                                                    std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCsv.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outCsv = analyticsMgr.exportMessAnalyticsCsv(stats);
    return {true, 200, ""};
}

BackendStatus HostelBackend::exportLeaveAnalyticsCsv(const std::string& token,
                                                     const LeaveAnalytics& stats,
                                                     std::string& outCsv,
                                                     std::time_t now) const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    outCsv.clear();
    AuthSession session;
    BackendStatus authSt = requireAuthenticated(token, "Warden", session, now);
    if (!authSt.ok) return authSt;

    outCsv = analyticsMgr.exportLeaveAnalyticsCsv(stats);
    return {true, 200, ""};
}
