#ifndef AUTH_MANAGER_H
#define AUTH_MANAGER_H

#include <ctime>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "dsa/ComplaintHashTable.h"
#include "managers/LeaveManager.h"
#include "managers/MessManager.h"
#include "managers/RoomManager.h"
#include "managers/RouteManager.h"
#include "models/AuthSession.h"
#include "models/StudentProfile.h"
#include "models/UserAccount.h"
#include "storage/UserRepository.h"

/*
 * Central user management and authentication service (PRD v2.0 USER-01..04):
 * - First-time Warden bootstrap strictly restricted to genuinely uninitialized installations.
 * - Student registration with Pending approval gating & unique rollNumber enforcement.
 * - Argon2id password hashing + constant-time verification via OpenSSL 3 libcrypto.
 * - CSPRNG server-side session tokens, expiration, logout invalidation, and login throttling.
 * - Protection against deactivating the last active Warden or students with active rooms.
 */
class AuthManager {
private:
    struct ThrottleEntry {
        int failedAttempts = 0;
        std::time_t lockedUntil = 0;
        std::time_t lastAttemptAt = 0;
    };

    std::vector<UserAccount> users;
    std::vector<StudentProfile> students;

    ComplaintHashTable<std::size_t> userIdIndex;
    ComplaintHashTable<std::size_t> studentIdIndex;
    ComplaintHashTable<std::size_t> userIdToStudentIndex;
    ComplaintHashTable<std::size_t> rollNoToStudentIndex;
    std::unordered_set<std::string> reservedStudentIds;
    std::unordered_set<std::string> reservedWardenIds;

    std::unordered_map<std::string, AuthSession> activeSessions;
    std::unordered_map<std::string, ThrottleEntry> accountThrottle;
    std::unordered_map<std::string, ThrottleEntry> unknownThrottle;
    std::deque<std::string> unknownThrottleOrder;

    UserRepository repository;
    int nextUserNum;
    int nextWardenNum;
    int nextStudentNum;
    bool authBootstrapped;
    bool initialized;

    static const int MAX_FAILED_ATTEMPTS = 5;
    static const int LOCKOUT_SECONDS = 300;
    static const std::size_t MAX_UNKNOWN_THROTTLE_ENTRIES = 512;
    static const std::time_t DEFAULT_SESSION_TTL_SECONDS = 86400;

    static bool isBlank(const std::string& text);
    static std::string normalizeText(const std::string& text);

    std::string generateStudentUserId();
    std::string generateWardenUserId();
    std::string generateStudentId();

    bool rebuildIndices(std::string& errorMessage);

    bool saveStateWithRollback(const std::vector<UserAccount>& prevUsers,
                               const std::vector<StudentProfile>& prevStudents,
                               int prevNextUserNum,
                               int prevNextWardenNum,
                               int prevNextStudentNum,
                               bool prevBootstrapped,
                               std::string& errorMessage);

    int countActiveWardens() const;
    bool hasAnyWardenRecord() const;

public:
    explicit AuthManager(const std::string& dataDir = "data");

    bool initialize(std::string& errorMessage);
    bool isInitialized() const;
    bool isAuthBootstrapped() const;

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    // True ONLY on a genuinely uninitialized installation with 0 wardens and authBootstrapped == false
    bool canRegisterInitialWarden() const;

    bool registerInitialWarden(const std::string& name,
                               const std::string& password,
                               std::string& outWardenId,
                               std::string& errorMessage,
                               std::time_t now = std::time(nullptr));

    bool createWardenAccount(const std::string& actingWardenId,
                             const std::string& name,
                             const std::string& password,
                             std::string& outWardenId,
                             std::string& errorMessage,
                             std::time_t now = std::time(nullptr));

    bool registerStudent(const std::string& name,
                         const std::string& rollNumber,
                         const std::string& password,
                         const std::string& preferredRoomId,
                         std::string& outUserId,
                         std::string& outStudentId,
                         std::string& errorMessage,
                         std::time_t now = std::time(nullptr));

    bool reviewStudentRegistration(const std::string& wardenId,
                                   const std::string& studentId,
                                   bool approve,
                                   std::string& errorMessage);

    // Used exclusively to roll back student approval if a paired initial room allocation fails
    bool rollbackStudentApprovalToPending(const std::string& studentId, std::string& errorMessage);

    bool setUserActive(const std::string& actingWardenId,
                       const std::string& targetUserId,
                       bool active,
                       const RoomManager* roomManager,
                       std::string& errorMessage);

    // Authentication & Session management
    bool login(const std::string& identifier, // userId, studentId, or rollNumber
               const std::string& password,
               AuthSession& outSession,
               std::string& errorMessage,
               std::time_t now = std::time(nullptr),
               std::time_t ttlSeconds = DEFAULT_SESSION_TTL_SECONDS);

    bool logout(const std::string& sessionToken, std::string& errorMessage);

    bool validateSession(const std::string& sessionToken,
                         AuthSession& outSession,
                         std::string& errorMessage,
                         std::time_t now = std::time(nullptr)) const;

    // Account profile & password management (owner-checked; returns PublicUserView without hashes)
    bool getOwnProfile(const std::string& userId,
                       PublicUserView& outUser,
                       StudentProfile& outStudentProfile,
                       bool& outHasStudentProfile,
                       std::string& errorMessage) const;

    bool updateOwnName(const std::string& userId,
                       const std::string& newName,
                       std::string& errorMessage);

    bool changePassword(const std::string& userId,
                        const std::string& currentPassword,
                        const std::string& newPassword,
                        std::string& errorMessage);

    // Lookups & Synchronization with downstream modules
    bool findStudentByStudentId(const std::string& studentId,
                                StudentProfile& outProfile,
                                PublicUserView& outAccount) const;

    bool findUserById(const std::string& userId, PublicUserView& outAccount) const;
    bool isApprovedActiveStudent(const std::string& studentId) const;
    bool isApprovedActiveWarden(const std::string& wardenId) const;

    std::vector<StudentProfile> getPendingStudentProfiles() const;
    std::vector<StudentProfile> getAllStudentProfiles() const;
    std::vector<PublicUserView> getAllPublicUsers() const;
    std::size_t countApprovedActiveStudents() const;
    std::size_t totalUsers() const;
    std::size_t totalStudents() const;
    std::size_t unknownThrottleCountForTesting() const { return unknownThrottle.size(); }

    // Reserves pre-existing historical IDs from legacy data so newly registered accounts never collide
    void reserveLegacyIds(const std::vector<std::string>& legacyStudentIds,
                          const std::vector<std::string>& legacyWardenIds);

    // Propagates approved active Students & Wardens to downstream managers
    void syncUsersToManagers(RoomManager* roomManager,
                             LeaveManager* leaveManager,
                             MessManager* messManager,
                             RouteManager* routeManager) const;
};

#endif
