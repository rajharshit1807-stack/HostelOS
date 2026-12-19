#ifndef HOSTEL_BACKEND_H
#define HOSTEL_BACKEND_H

#include <ctime>
#include <mutex>
#include <string>
#include <vector>
#include "managers/AnalyticsManager.h"
#include "managers/AuthManager.h"
#include "managers/ComplaintManager.h"
#include "managers/LeaveManager.h"
#include "managers/MessManager.h"
#include "managers/RoomManager.h"
#include "managers/RouteManager.h"

struct BackendStatus {
    bool ok = false;
    int httpStatus = 500;
    std::string message;
};

/*
 * Thread-safe, session-authorized backend facade unifying all 7 HostelOS modules
 * for both main.cpp console workflows and future Day 7 Crow HTTP/JSON endpoints.
 *
 * Concurrency note: An internal recursive_mutex serializes in-process requests
 * across Crow worker threads. Persistence still assumes a single OS process per dataDir.
 */
class HostelBackend {
private:
    mutable std::recursive_mutex stateMutex;

    AuthManager authMgr;
    ComplaintManager complaintMgr;
    RoomManager roomMgr;
    LeaveManager leaveMgr;
    MessManager messMgr;
    RouteManager routeMgr;
    AnalyticsManager analyticsMgr;
    bool initialized;

    BackendStatus requireAuthenticated(const std::string& token,
                                       const std::string& requiredRole,
                                       AuthSession& outSession,
                                       std::time_t now) const;

    static int classifyErrorStatus(const std::string& errorMessage, int fallbackStatus = 400);
    static std::string extractBlockPrefix(const std::string& roomDisplay);

public:
    explicit HostelBackend(const std::string& dataDir = "data");

    bool initialize(std::string& errorMessage, std::time_t now = std::time(nullptr));
    bool isInitialized() const;

    // Safe mess timezone configuration accessor for console/API timestamp display
    int getMessTimezoneOffsetMinutes() const;

    // Explicit test-only fault-injection hooks (must not be exposed via HTTP handlers)
    void setRoomFaultInjectionForTesting(bool writeFail, bool midCommitCrash);
    void setAuthFaultInjectionForTesting(bool writeFail);
    void setMessFaultInjectionForTesting(bool writeFail, bool midCommitCrash);

    // ================= 1. AUTHENTICATION & USER MANAGEMENT =================
    bool canRegisterInitialWarden() const;

    BackendStatus registerInitialWarden(const std::string& name,
                                        const std::string& password,
                                        std::string& outWardenId,
                                        std::time_t now = std::time(nullptr));

    BackendStatus createWarden(const std::string& token,
                               const std::string& name,
                               const std::string& password,
                               std::string& outWardenId,
                               std::time_t now = std::time(nullptr));

    BackendStatus registerStudent(const std::string& name,
                                  const std::string& rollNumber,
                                  const std::string& password,
                                  const std::string& preferredRoomId,
                                  std::string& outUserId,
                                  std::string& outStudentId,
                                  std::time_t now = std::time(nullptr));

    BackendStatus login(const std::string& identifier,
                        const std::string& password,
                        AuthSession& outSession,
                        std::time_t now = std::time(nullptr),
                        std::time_t ttlSeconds = 86400);

    BackendStatus logout(const std::string& token);

    BackendStatus validateSession(const std::string& token,
                                  AuthSession& outSession,
                                  std::time_t now = std::time(nullptr)) const;

    BackendStatus getOwnProfile(const std::string& token,
                                PublicUserView& outUser,
                                StudentProfile& outStudent,
                                bool& outHasStudent,
                                std::time_t now = std::time(nullptr)) const;

    BackendStatus updateOwnName(const std::string& token,
                                const std::string& newName,
                                std::time_t now = std::time(nullptr));

    BackendStatus changePassword(const std::string& token,
                                 const std::string& currentPassword,
                                 const std::string& newPassword,
                                 std::time_t now = std::time(nullptr));

    // Coordinates student approval + optional room allocation with atomic rollback if allocation fails
    BackendStatus reviewStudentRegistration(const std::string& token,
                                            const std::string& studentId,
                                            bool approve,
                                            const std::string& allocateRoomId,
                                            std::string& outAllocationId,
                                            std::time_t now = std::time(nullptr));

    BackendStatus setUserActive(const std::string& token,
                                const std::string& targetUserId,
                                bool active,
                                std::time_t now = std::time(nullptr));

    BackendStatus getPendingStudents(const std::string& token,
                                     std::vector<StudentProfile>& outProfiles,
                                     std::time_t now = std::time(nullptr)) const;

    BackendStatus getAllStudents(const std::string& token,
                                 std::vector<StudentProfile>& outProfiles,
                                 std::time_t now = std::time(nullptr)) const;

    BackendStatus getAllUsers(const std::string& token,
                              std::vector<PublicUserView>& outUsers,
                              std::time_t now = std::time(nullptr)) const;

    // ================= 2. COMPLAINT MANAGEMENT =================
    BackendStatus submitComplaint(const std::string& token,
                                  const std::string& category,
                                  const std::string& issue,
                                  const std::string& description,
                                  std::string& outComplaintId,
                                  std::time_t now = std::time(nullptr));

    BackendStatus getOwnComplaints(const std::string& token,
                                   std::vector<Complaint>& outComplaints,
                                   std::time_t now = std::time(nullptr)) const;

    BackendStatus findOwnComplaint(const std::string& token,
                                   const std::string& complaintId,
                                   Complaint& outComplaint,
                                   std::vector<ComplaintEvent>& outHistory,
                                   std::time_t now = std::time(nullptr)) const;

    BackendStatus getAllComplaints(const std::string& token,
                                   std::vector<Complaint>& outComplaints,
                                   std::time_t now = std::time(nullptr)) const;

    BackendStatus getPrioritizedComplaints(const std::string& token,
                                           std::vector<Complaint>& outPending,
                                           std::vector<Complaint>& outInProgress,
                                           std::time_t now = std::time(nullptr)) const;

    BackendStatus findComplaintForWarden(const std::string& token,
                                         const std::string& complaintId,
                                         Complaint& outComplaint,
                                         std::time_t now = std::time(nullptr)) const;

    BackendStatus filterComplaints(const std::string& token,
                                   const std::string& category,
                                   const std::string& priority,
                                   const std::string& status,
                                   const std::string& deadlineState,
                                   std::vector<Complaint>& outComplaints,
                                   std::time_t now = std::time(nullptr)) const;

    BackendStatus updateComplaintStatus(const std::string& token,
                                        const std::string& complaintId,
                                        const std::string& newStatus,
                                        const std::string& notes,
                                        std::time_t now = std::time(nullptr));

    BackendStatus overrideComplaintPriority(const std::string& token,
                                            const std::string& complaintId,
                                            const std::string& newPriority,
                                            const std::string& reason,
                                            std::time_t now = std::time(nullptr));

    BackendStatus undoComplaintStatusChange(const std::string& token,
                                            const std::string& reason,
                                            std::string& outUndoneId,
                                            std::time_t now = std::time(nullptr));

    BackendStatus getComplaintHistory(const std::string& token,
                                      const std::string& complaintIdFilter,
                                      std::vector<ComplaintEvent>& outEvents,
                                      std::time_t now = std::time(nullptr)) const;

    // ================= 3. ROOM MANAGEMENT =================
    BackendStatus getPublicRooms(const std::string& token,
                                 bool onlyAvailable,
                                 const std::string& blockFilter,
                                 const std::string& roomNumberFilter,
                                 int minCapacity,
                                 std::vector<RoomAvailabilityView>& outRooms,
                                 std::time_t now = std::time(nullptr)) const;

    BackendStatus getOwnActiveRoomDisplay(const std::string& token,
                                          bool& outHasRoom,
                                          std::string& outDisplay,
                                          std::string& outRoomId,
                                          std::time_t now = std::time(nullptr)) const;

    BackendStatus getOwnActiveRoomBlockNodeId(const std::string& token,
                                              std::string& outBlockNodeId,
                                              std::time_t now = std::time(nullptr)) const;

    BackendStatus getOwnRoomHistory(const std::string& token,
                                    std::vector<RoomAllocation>& outAllocations,
                                    std::vector<RoomTransferRequest>& outTransfers,
                                    std::time_t now = std::time(nullptr)) const;

    BackendStatus requestRoomTransfer(const std::string& token,
                                      const std::string& toRoomId,
                                      const std::string& reason,
                                      std::string& outTransferId,
                                      std::time_t now = std::time(nullptr));

    BackendStatus createBlock(const std::string& token,
                              const std::string& blockName,
                              std::string& outBlockId,
                              std::time_t now = std::time(nullptr));

    BackendStatus linkBlockToCampusNode(const std::string& token,
                                        const std::string& blockId,
                                        const std::string& nodeId,
                                        std::time_t now = std::time(nullptr));

    BackendStatus setBlockActive(const std::string& token,
                                 const std::string& blockId,
                                 bool active,
                                 std::time_t now = std::time(nullptr));

    BackendStatus createRoom(const std::string& token,
                             const std::string& blockId,
                             const std::string& roomNumber,
                             int capacity,
                             std::string& outRoomId,
                             std::time_t now = std::time(nullptr));

    BackendStatus updateRoomCapacity(const std::string& token,
                                     const std::string& roomId,
                                     int newCapacity,
                                     std::time_t now = std::time(nullptr));

    BackendStatus updateRoomNumber(const std::string& token,
                                   const std::string& roomId,
                                   const std::string& newRoomNumber,
                                   std::time_t now = std::time(nullptr));

    BackendStatus setRoomActive(const std::string& token,
                                const std::string& roomId,
                                bool active,
                                std::time_t now = std::time(nullptr));

    BackendStatus allocateStudent(const std::string& token,
                                  const std::string& studentId,
                                  const std::string& roomId,
                                  std::string& outAllocationId,
                                  std::time_t now = std::time(nullptr));

    BackendStatus vacateStudent(const std::string& token,
                                const std::string& studentId,
                                std::time_t now = std::time(nullptr));

    BackendStatus decideTransfer(const std::string& token,
                                 const std::string& transferId,
                                 bool approve,
                                 const std::string& note,
                                 std::time_t now = std::time(nullptr));

    BackendStatus getAllBlocks(const std::string& token,
                               std::vector<HostelBlock>& outBlocks,
                               std::time_t now = std::time(nullptr)) const;

    BackendStatus getAllRoomsForWarden(const std::string& token,
                                       bool onlyAvailable,
                                       const std::string& blockFilter,
                                       const std::string& roomNumberFilter,
                                       int minCapacity,
                                       std::vector<Room>& outRooms,
                                       std::time_t now = std::time(nullptr)) const;

    BackendStatus getPendingTransfers(const std::string& token,
                                      std::vector<RoomTransferRequest>& outTransfers,
                                      std::time_t now = std::time(nullptr)) const;

    BackendStatus getRoomAuditHistory(const std::string& token,
                                      std::vector<RoomAllocation>& outAllocations,
                                      std::vector<RoomTransferRequest>& outTransfers,
                                      std::time_t now = std::time(nullptr)) const;

    // ================= 4. MESS MANAGEMENT =================
    BackendStatus getWeeklyMenu(const std::string& token,
                                const std::string& weekdayFilter,
                                std::vector<MessMenuEntry>& outMenu,
                                std::vector<MealDeadline>& outDeadlines,
                                std::time_t now = std::time(nullptr)) const;

    BackendStatus optOutMeal(const std::string& token,
                             const std::string& mealDate,
                             const std::string& meal,
                             std::time_t now = std::time(nullptr));

    BackendStatus cancelMealOptOut(const std::string& token,
                                   const std::string& mealDate,
                                   const std::string& meal,
                                   std::time_t now = std::time(nullptr));

    BackendStatus getOwnMealPreferences(const std::string& token,
                                        std::vector<MealPreference>& outPrefs,
                                        std::time_t now = std::time(nullptr)) const;

    BackendStatus updateMenuEntry(const std::string& token,
                                  const std::string& weekday,
                                  const std::string& meal,
                                  const std::string& menuText,
                                  bool enabled,
                                  std::time_t now = std::time(nullptr));

    BackendStatus updateMealDeadline(const std::string& token,
                                     const std::string& meal,
                                     const std::string& cutoffTime,
                                     int dayOffset,
                                     const std::string& serviceTime,
                                     std::time_t now = std::time(nullptr));

    BackendStatus getMealDemandSummary(const std::string& token,
                                       const std::string& mealDate,
                                       const std::string& meal,
                                       MealDemandSummary& outSummary,
                                       std::time_t now = std::time(nullptr));

    BackendStatus getFinalizedMealCounts(const std::string& token,
                                         const std::string& fromDate,
                                         const std::string& toDate,
                                         const std::string& mealFilter,
                                         std::vector<MealCountRecord>& outCounts,
                                         std::string& outCsvExport,
                                         std::time_t now = std::time(nullptr));

    // ================= 5. LEAVE MANAGEMENT =================
    BackendStatus submitLeave(const std::string& token,
                              std::time_t departureAt,
                              std::time_t returnAt,
                              const std::string& reason,
                              std::string& outLeaveId,
                              std::time_t now = std::time(nullptr));

    BackendStatus editPendingLeave(const std::string& token,
                                   const std::string& leaveId,
                                   std::time_t newDep,
                                   std::time_t newRet,
                                   const std::string& newReason,
                                   std::time_t now = std::time(nullptr));

    BackendStatus cancelLeave(const std::string& token,
                              const std::string& leaveId,
                              std::time_t now = std::time(nullptr));

    BackendStatus getOwnLeaves(const std::string& token,
                               std::vector<LeaveRequest>& outLeaves,
                               std::time_t now = std::time(nullptr)) const;

    BackendStatus findOwnLeave(const std::string& token,
                               const std::string& leaveId,
                               LeaveRequest& outLeave,
                               std::time_t now = std::time(nullptr)) const;

    BackendStatus getPendingLeavesFifo(const std::string& token,
                                       std::vector<LeaveRequest>& outLeaves,
                                       std::time_t now = std::time(nullptr)) const;

    BackendStatus decideLeave(const std::string& token,
                              const std::string& leaveId,
                              bool approve,
                              const std::string& note,
                              std::time_t now = std::time(nullptr));

    BackendStatus getAllLeaves(const std::string& token,
                               const std::string& statusFilter,
                               std::vector<LeaveRequest>& outLeaves,
                               std::time_t now = std::time(nullptr)) const;

    BackendStatus getScheduledActiveLeaves(const std::string& token,
                                           std::vector<LeaveRequest>& outLeaves,
                                           std::time_t now = std::time(nullptr)) const;

    // ================= 6. CAMPUS ROUTE OPTIMIZATION (READ: AUTHENTICATED; WRITE/COMPLAINT: WARDEN ONLY) =================
    BackendStatus addCampusNode(const std::string& token,
                                const std::string& name,
                                const std::string& type,
                                std::string& outNodeId,
                                std::time_t now = std::time(nullptr));

    BackendStatus updateCampusNode(const std::string& token,
                                   const std::string& nodeId,
                                   const std::string& newName,
                                   const std::string& newType,
                                   std::time_t now = std::time(nullptr));

    BackendStatus removeCampusNode(const std::string& token,
                                   const std::string& nodeId,
                                   std::time_t now = std::time(nullptr));

    BackendStatus addCampusEdge(const std::string& token,
                                const std::string& fromNodeId,
                                const std::string& toNodeId,
                                long long distanceMetres,
                                std::time_t now = std::time(nullptr));

    BackendStatus updateCampusEdge(const std::string& token,
                                   const std::string& fromNodeId,
                                   const std::string& toNodeId,
                                   long long newDistanceMetres,
                                   std::time_t now = std::time(nullptr));

    BackendStatus removeCampusEdge(const std::string& token,
                                   const std::string& fromNodeId,
                                   const std::string& toNodeId,
                                   std::time_t now = std::time(nullptr));

    BackendStatus getCampusGraph(const std::string& token,
                                 std::vector<CampusNode>& outNodes,
                                 std::vector<CampusEdge>& outEdges,
                                 std::time_t now = std::time(nullptr)) const;

    BackendStatus findShortestRoute(const std::string& token,
                                    const std::string& sourceNodeId,
                                    const std::string& destinationNodeId,
                                    ShortestPathResult& outRoute,
                                    std::time_t now = std::time(nullptr)) const;

    BackendStatus findRouteToComplaintBlock(const std::string& token,
                                            const std::string& sourceNodeId,
                                            const std::string& complaintId,
                                            ShortestPathResult& outRoute,
                                            std::time_t now = std::time(nullptr)) const;

    // ================= 7. ANALYTICS & REPORTING (WARDEN ONLY) =================
    BackendStatus getHostelOverview(const std::string& token,
                                    HostelOverview& outOverview,
                                    std::time_t now = std::time(nullptr));

    BackendStatus getComplaintAnalytics(const std::string& token,
                                        std::time_t fromAt,
                                        std::time_t toAt,
                                        const std::string& categoryFilter,
                                        const std::string& priorityFilter,
                                        const std::string& blockFilter,
                                        ComplaintAnalytics& outStats,
                                        std::time_t now = std::time(nullptr)) const;

    BackendStatus getRoomAnalytics(const std::string& token,
                                   RoomAnalytics& outStats,
                                   std::time_t now = std::time(nullptr)) const;

    BackendStatus getMessAnalytics(const std::string& token,
                                     const std::string& fromDate,
                                     const std::string& toDate,
                                     MessAnalytics& outStats,
                                     std::time_t now = std::time(nullptr));

    BackendStatus getLeaveAnalytics(const std::string& token,
                                      std::time_t fromAt,
                                      std::time_t toAt,
                                      LeaveAnalytics& outStats,
                                      std::time_t now = std::time(nullptr)) const;

    BackendStatus exportHostelOverviewCsv(const std::string& token,
                                          const HostelOverview& overview,
                                          std::string& outCsv,
                                          std::time_t now = std::time(nullptr)) const;

    BackendStatus exportComplaintAnalyticsCsv(const std::string& token,
                                              const ComplaintAnalytics& stats,
                                              std::string& outCsv,
                                              std::time_t now = std::time(nullptr)) const;

    BackendStatus exportRoomAnalyticsCsv(const std::string& token,
                                         const RoomAnalytics& stats,
                                         std::string& outCsv,
                                         std::time_t now = std::time(nullptr)) const;

    BackendStatus exportMessAnalyticsCsv(const std::string& token,
                                         const MessAnalytics& stats,
                                         std::string& outCsv,
                                         std::time_t now = std::time(nullptr)) const;

    BackendStatus exportLeaveAnalyticsCsv(const std::string& token,
                                          const LeaveAnalytics& stats,
                                          std::string& outCsv,
                                          std::time_t now = std::time(nullptr)) const;
};

#endif
