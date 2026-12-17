#include "managers/AuthManager.h"
#include "security/PasswordHasher.h"

#include <cctype>

AuthManager::AuthManager(const std::string& dataDir)
    : userIdIndex(64),
      studentIdIndex(64),
      userIdToStudentIndex(64),
      rollNoToStudentIndex(64),
      repository(dataDir),
      nextUserNum(101),
      nextWardenNum(101),
      nextStudentNum(101),
      authBootstrapped(false),
      initialized(false) {}

bool AuthManager::isBlank(const std::string& text) {
    for (char ch : text) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

std::string AuthManager::normalizeText(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    std::string result;
    for (std::size_t i = start; i < end; ++i) {
        result += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    }
    return result;
}

std::string AuthManager::generateStudentUserId() {
    std::string id;
    do {
        id = "USR-" + std::to_string(nextUserNum++);
    } while (userIdIndex.contains(id));
    return id;
}

std::string AuthManager::generateWardenUserId() {
    std::string id;
    do {
        id = "WRD-" + std::to_string(nextWardenNum++);
    } while (userIdIndex.contains(id) || reservedWardenIds.count(id) > 0);
    return id;
}

std::string AuthManager::generateStudentId() {
    std::string id;
    do {
        id = "STU-" + std::to_string(nextStudentNum++);
    } while (studentIdIndex.contains(id) || reservedStudentIds.count(id) > 0);
    return id;
}

bool AuthManager::rebuildIndices(std::string& errorMessage) {
    userIdIndex.clear();
    studentIdIndex.clear();
    userIdToStudentIndex.clear();
    rollNoToStudentIndex.clear();

    for (std::size_t i = 0; i < users.size(); ++i) {
        if (!users[i].isValid()) {
            errorMessage = "Invalid user account while rebuilding index.";
            return false;
        }
        if (!userIdIndex.insert(users[i].getUserId(), i)) {
            errorMessage = "Duplicate userId '" + users[i].getUserId() + "'.";
            return false;
        }
    }

    for (std::size_t i = 0; i < students.size(); ++i) {
        const StudentProfile& sp = students[i];
        if (!sp.isValid()) {
            errorMessage = "Invalid student profile while rebuilding index.";
            return false;
        }
        if (!studentIdIndex.insert(sp.getStudentId(), i) ||
            !userIdToStudentIndex.insert(sp.getUserId(), i) ||
            !rollNoToStudentIndex.insert(normalizeText(sp.getRollNumber()), i)) {
            errorMessage = "Duplicate student index key for '" + sp.getStudentId() + "'.";
            return false;
        }
    }
    return true;
}

bool AuthManager::saveStateWithRollback(const std::vector<UserAccount>& prevUsers,
                                        const std::vector<StudentProfile>& prevStudents,
                                        int prevNextUserNum,
                                        int prevNextWardenNum,
                                        int prevNextStudentNum,
                                        bool prevBootstrapped,
                                        std::string& errorMessage) {
    if (repository.saveAll(users, students, nextUserNum, nextWardenNum,
                           nextStudentNum, authBootstrapped, errorMessage)) {
        return true;
    }

    users = prevUsers;
    students = prevStudents;
    nextUserNum = prevNextUserNum;
    nextWardenNum = prevNextWardenNum;
    nextStudentNum = prevNextStudentNum;
    authBootstrapped = prevBootstrapped;
    std::string rbErr;
    rebuildIndices(rbErr);
    return false;
}

int AuthManager::countActiveWardens() const {
    int count = 0;
    for (const UserAccount& u : users) {
        if (u.getRole() == "Warden" && u.canAuthenticate()) {
            ++count;
        }
    }
    return count;
}

bool AuthManager::hasAnyWardenRecord() const {
    for (const UserAccount& u : users) {
        if (u.getRole() == "Warden") {
            return true;
        }
    }
    return false;
}

bool AuthManager::initialize(std::string& errorMessage) {
    errorMessage.clear();
    std::vector<UserAccount> loadedUsers;
    std::vector<StudentProfile> loadedStudents;
    int nextUsr = 101, nextWrd = 101, nextStu = 101;
    bool bootstrapped = false;

    if (!repository.loadAll(loadedUsers, loadedStudents, nextUsr, nextWrd,
                            nextStu, bootstrapped, errorMessage)) {
        initialized = false;
        return false;
    }

    users.swap(loadedUsers);
    students.swap(loadedStudents);
    nextUserNum = nextUsr;
    nextWardenNum = nextWrd;
    nextStudentNum = nextStu;
    authBootstrapped = bootstrapped;
    reservedStudentIds.clear();
    reservedWardenIds.clear();
    activeSessions.clear();
    accountThrottle.clear();
    unknownThrottle.clear();
    unknownThrottleOrder.clear();

    if (!rebuildIndices(errorMessage)) {
        initialized = false;
        return false;
    }

    initialized = true;
    return true;
}

bool AuthManager::isInitialized() const { return initialized; }
bool AuthManager::isAuthBootstrapped() const { return authBootstrapped; }

void AuthManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

void AuthManager::setSimulateMidCommitCrash(bool shouldCrash) {
    repository.setSimulateMidCommitCrash(shouldCrash);
}

void AuthManager::setSimulateBackupRestoreFailure(bool shouldFail) {
    repository.setSimulateBackupRestoreFailure(shouldFail);
}

bool AuthManager::canRegisterInitialWarden() const {
    return initialized && !authBootstrapped && !hasAnyWardenRecord();
}

bool AuthManager::registerInitialWarden(const std::string& name,
                                        const std::string& password,
                                        std::string& outWardenId,
                                        std::string& errorMessage,
                                        std::time_t now) {
    outWardenId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (!canRegisterInitialWarden()) {
        errorMessage = "Initial Warden setup is locked: installation is already initialized.";
        return false;
    }
    if (isBlank(name) || now <= 0) {
        errorMessage = "Invalid Warden name or timestamp.";
        return false;
    }

    std::string hash;
    if (!PasswordHasher::hashPassword(password, hash, errorMessage)) {
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    const std::string wrdId = generateWardenUserId();
    UserAccount warden(wrdId, name, "Warden", hash, "Approved", true, now);
    if (!warden.isValid()) {
        nextWardenNum = pWrd;
        errorMessage = "Failed to construct initial Warden account.";
        return false;
    }

    users.push_back(warden);
    userIdIndex.insert(wrdId, users.size() - 1);
    authBootstrapped = true;

    if (!saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage)) {
        return false;
    }

    outWardenId = wrdId;
    return true;
}

bool AuthManager::createWardenAccount(const std::string& actingWardenId,
                                      const std::string& name,
                                      const std::string& password,
                                      std::string& outWardenId,
                                      std::string& errorMessage,
                                      std::time_t now) {
    outWardenId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (!isApprovedActiveWarden(actingWardenId)) {
        errorMessage = "Unauthorized: only an active approved Warden may create Warden accounts.";
        return false;
    }
    if (isBlank(name) || now <= 0) {
        errorMessage = "Invalid Warden name or timestamp.";
        return false;
    }

    std::string hash;
    if (!PasswordHasher::hashPassword(password, hash, errorMessage)) {
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    const std::string wrdId = generateWardenUserId();
    UserAccount warden(wrdId, name, "Warden", hash, "Approved", true, now);
    if (!warden.isValid()) {
        nextWardenNum = pWrd;
        errorMessage = "Failed to create Warden account.";
        return false;
    }

    users.push_back(warden);
    userIdIndex.insert(wrdId, users.size() - 1);
    authBootstrapped = true;

    if (!saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage)) {
        return false;
    }

    outWardenId = wrdId;
    return true;
}

bool AuthManager::registerStudent(const std::string& name,
                                  const std::string& rollNumber,
                                  const std::string& password,
                                  const std::string& preferredRoomId,
                                  std::string& outUserId,
                                  std::string& outStudentId,
                                  std::string& errorMessage,
                                  std::time_t now) {
    outUserId.clear();
    outStudentId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (!authBootstrapped || !hasAnyWardenRecord()) {
        errorMessage = "Student self-registration is disabled until initial Warden setup has been completed.";
        return false;
    }
    if (isBlank(name) || isBlank(rollNumber) || now <= 0) {
        errorMessage = "Student name, roll number, and valid timestamp are required.";
        return false;
    }
    const std::string normRoll = normalizeText(rollNumber);
    if (rollNoToStudentIndex.contains(normRoll)) {
        errorMessage = "Roll number '" + rollNumber + "' is already registered.";
        return false;
    }

    std::string hash;
    if (!PasswordHasher::hashPassword(password, hash, errorMessage)) {
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    const std::string usrId = generateStudentUserId();
    const std::string stuId = generateStudentId();
    UserAccount account(usrId, name, "Student", hash, "Pending", true, now);
    StudentProfile profile(stuId, usrId, rollNumber, preferredRoomId);
    if (!account.isValid() || !profile.isValid()) {
        nextUserNum = pUsr;
        nextStudentNum = pStu;
        errorMessage = "Invalid student registration details.";
        return false;
    }

    users.push_back(account);
    userIdIndex.insert(usrId, users.size() - 1);
    students.push_back(profile);
    const std::size_t sIdx = students.size() - 1;
    studentIdIndex.insert(stuId, sIdx);
    userIdToStudentIndex.insert(usrId, sIdx);
    rollNoToStudentIndex.insert(normRoll, sIdx);
    authBootstrapped = true;

    if (!saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage)) {
        return false;
    }

    outUserId = usrId;
    outStudentId = stuId;
    return true;
}

bool AuthManager::reviewStudentRegistration(const std::string& wardenId,
                                            const std::string& studentId,
                                            bool approve,
                                            std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (!isApprovedActiveWarden(wardenId)) {
        errorMessage = "Unauthorized: only an active approved Warden may review registrations.";
        return false;
    }
    std::size_t sIdx = 0;
    if (!studentIdIndex.find(studentId, sIdx)) {
        errorMessage = "Student ID '" + studentId + "' not found.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(students[sIdx].getUserId(), uIdx)) {
        errorMessage = "Associated user record missing for student '" + studentId + "'.";
        return false;
    }
    if (users[uIdx].getApprovalStatus() != "Pending") {
        errorMessage = "Student '" + studentId + "' registration is already finalized (" +
                       users[uIdx].getApprovalStatus() + ").";
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    users[uIdx].setApprovalStatus(approve ? "Approved" : "Rejected");
    return saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage);
}

bool AuthManager::rollbackStudentApprovalToPending(const std::string& studentId, std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    std::size_t sIdx = 0;
    if (!studentIdIndex.find(studentId, sIdx)) {
        errorMessage = "Student ID '" + studentId + "' not found.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(students[sIdx].getUserId(), uIdx)) {
        errorMessage = "User account missing for student '" + studentId + "'.";
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    users[uIdx].setApprovalStatus("Pending");
    return saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage);
}

bool AuthManager::setUserActive(const std::string& actingWardenId,
                                const std::string& targetUserId,
                                bool active,
                                const RoomManager* roomManager,
                                std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (!isApprovedActiveWarden(actingWardenId)) {
        errorMessage = "Unauthorized: only an active approved Warden may update user active status.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(targetUserId, uIdx)) {
        errorMessage = "User ID '" + targetUserId + "' not found.";
        return false;
    }

    UserAccount& target = users[uIdx];
    if (!active && target.getRole() == "Warden" && target.canAuthenticate() &&
        countActiveWardens() <= 1) {
        errorMessage = "Cannot deactivate the last active Warden account.";
        return false;
    }

    if (!active && target.getRole() == "Student" && roomManager != nullptr && roomManager->isInitialized()) {
        std::size_t sIdx = 0;
        if (userIdToStudentIndex.find(targetUserId, sIdx) &&
            roomManager->hasActiveAllocation(students[sIdx].getStudentId())) {
            errorMessage = "Cannot deactivate student '" + students[sIdx].getStudentId() +
                           "' while an active room allocation exists. Vacate the room first.";
            return false;
        }
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    target.setActive(active);
    if (!saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage)) {
        return false;
    }

    if (!active) {
        for (auto it = activeSessions.begin(); it != activeSessions.end();) {
            if (it->second.userId == targetUserId) {
                it = activeSessions.erase(it);
            } else {
                ++it;
            }
        }
    }
    return true;
}

bool AuthManager::login(const std::string& identifier,
                        const std::string& password,
                        AuthSession& outSession,
                        std::string& errorMessage,
                        std::time_t now,
                        std::time_t ttlSeconds) {
    outSession = AuthSession{};
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (isBlank(identifier) || password.empty() || now <= 0 || ttlSeconds <= 0) {
        errorMessage = "Invalid login credentials or timestamp.";
        return false;
    }

    const std::string normKey = normalizeText(identifier);

    // 1. Resolve identifier to canonical account FIRST so throttling shares a single counter across all aliases
    std::size_t uIdx = 0;
    std::size_t sIdx = 0;
    bool hasUser = userIdIndex.find(identifier, uIdx);
    bool hasStudent = false;
    if (hasUser) {
        if (users[uIdx].getRole() == "Student") {
            hasStudent = userIdToStudentIndex.find(users[uIdx].getUserId(), sIdx);
        }
    } else if (studentIdIndex.find(identifier, sIdx)) {
        hasStudent = true;
        hasUser = userIdIndex.find(students[sIdx].getUserId(), uIdx);
    } else if (rollNoToStudentIndex.find(normKey, sIdx)) {
        hasStudent = true;
        hasUser = userIdIndex.find(students[sIdx].getUserId(), uIdx);
    }

    if (!hasUser) {
        auto unkIt = unknownThrottle.find(normKey);
        if (unkIt != unknownThrottle.end()) {
            if (unkIt->second.lockedUntil > now) {
                errorMessage = "Too many failed login attempts. Please try again later.";
                return false;
            }
            if (unkIt->second.lockedUntil > 0 && now >= unkIt->second.lockedUntil) {
                unkIt->second.failedAttempts = 0;
                unkIt->second.lockedUntil = 0;
            }
        } else if (unknownThrottle.size() >= MAX_UNKNOWN_THROTTLE_ENTRIES) {
            // Bound unknown identifier cache by pruning stale entries / evicting oldest
            while (!unknownThrottleOrder.empty() &&
                   unknownThrottle.size() >= MAX_UNKNOWN_THROTTLE_ENTRIES) {
                std::string oldest = unknownThrottleOrder.front();
                unknownThrottleOrder.pop_front();
                unknownThrottle.erase(oldest);
            }
        }

        const bool isNewKey = (unknownThrottle.find(normKey) == unknownThrottle.end());
        ThrottleEntry& entry = unknownThrottle[normKey];
        if (isNewKey) {
            unknownThrottleOrder.push_back(normKey);
        }
        entry.lastAttemptAt = now;
        if (++entry.failedAttempts >= MAX_FAILED_ATTEMPTS) {
            entry.lockedUntil = now + LOCKOUT_SECONDS;
        }
        errorMessage = "Invalid credentials.";
        return false;
    }

    const UserAccount& account = users[uIdx];
    const std::string canonicalKey = account.getUserId();
    auto accIt = accountThrottle.find(canonicalKey);
    if (accIt != accountThrottle.end()) {
        if (accIt->second.lockedUntil > now) {
            errorMessage = "Too many failed login attempts. Please try again later.";
            return false;
        }
        if (accIt->second.lockedUntil > 0 && now >= accIt->second.lockedUntil) {
            accIt->second.failedAttempts = 0;
            accIt->second.lockedUntil = 0;
        }
    }

    bool match = false;
    std::string verifyErr;
    if (!PasswordHasher::verifyPassword(password, account.getPasswordHash(), match, verifyErr)) {
        errorMessage = "Authentication verification error: " + verifyErr;
        return false;
    }
    if (!match) {
        ThrottleEntry& entry = accountThrottle[canonicalKey];
        entry.lastAttemptAt = now;
        if (++entry.failedAttempts >= MAX_FAILED_ATTEMPTS) {
            entry.lockedUntil = now + LOCKOUT_SECONDS;
        }
        errorMessage = "Invalid credentials.";
        return false;
    }

    if (!account.isActive()) {
        errorMessage = "Account is deactivated. Contact the hostel Warden.";
        return false;
    }
    if (account.getApprovalStatus() == "Pending") {
        errorMessage = "Registration is still pending Warden approval.";
        return false;
    }
    if (account.getApprovalStatus() == "Rejected") {
        errorMessage = "Registration was rejected by the hostel office.";
        return false;
    }

    std::string token;
    if (!PasswordHasher::generateSessionToken(token, errorMessage)) {
        return false;
    }

    accountThrottle.erase(canonicalKey);

    AuthSession session;
    session.token = token;
    session.userId = account.getUserId();
    session.studentId = hasStudent ? students[sIdx].getStudentId() : "";
    session.role = account.getRole();
    session.name = account.getName();
    session.createdAt = now;
    session.expiresAt = now + ttlSeconds;
    session.valid = true;

    activeSessions[token] = session;
    outSession = session;
    return true;
}

bool AuthManager::logout(const std::string& sessionToken, std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    auto it = activeSessions.find(sessionToken);
    if (it == activeSessions.end()) {
        errorMessage = "Invalid or already logged-out session.";
        return false;
    }
    activeSessions.erase(it);
    return true;
}

bool AuthManager::validateSession(const std::string& sessionToken,
                                  AuthSession& outSession,
                                  std::string& errorMessage,
                                  std::time_t now) const {
    outSession = AuthSession{};
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    if (isBlank(sessionToken)) {
        errorMessage = "Missing authentication session token.";
        return false;
    }
    auto it = activeSessions.find(sessionToken);
    if (it == activeSessions.end()) {
        errorMessage = "Invalid or logged-out session token.";
        return false;
    }
    if (it->second.isExpired(now)) {
        errorMessage = "Session has expired. Please log in again.";
        return false;
    }

    std::size_t uIdx = 0;
    if (!userIdIndex.find(it->second.userId, uIdx) || !users[uIdx].canAuthenticate()) {
        errorMessage = "Account is no longer active or approved.";
        return false;
    }
    outSession = it->second;
    outSession.name = users[uIdx].getName();
    return true;
}

bool AuthManager::getOwnProfile(const std::string& userId,
                                PublicUserView& outUser,
                                StudentProfile& outStudentProfile,
                                bool& outHasStudentProfile,
                                std::string& errorMessage) const {
    outHasStudentProfile = false;
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(userId, uIdx)) {
        errorMessage = "User ID '" + userId + "' not found.";
        return false;
    }
    outUser = users[uIdx].toPublicView();
    std::size_t sIdx = 0;
    if (userIdToStudentIndex.find(userId, sIdx)) {
        outStudentProfile = students[sIdx];
        outHasStudentProfile = true;
    }
    return true;
}

bool AuthManager::updateOwnName(const std::string& userId,
                                const std::string& newName,
                                std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(userId, uIdx)) {
        errorMessage = "User ID '" + userId + "' not found.";
        return false;
    }
    if (!users[uIdx].canAuthenticate()) {
        errorMessage = "Account is not active and approved.";
        return false;
    }
    if (isBlank(newName)) {
        errorMessage = "Name cannot be empty.";
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    if (!users[uIdx].setName(newName)) {
        errorMessage = "Failed to update name.";
        return false;
    }
    return saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage);
}

bool AuthManager::changePassword(const std::string& userId,
                                 const std::string& currentPassword,
                                 const std::string& newPassword,
                                 std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "AuthManager is not initialized.";
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(userId, uIdx)) {
        errorMessage = "User ID '" + userId + "' not found.";
        return false;
    }
    if (!users[uIdx].canAuthenticate()) {
        errorMessage = "Account is not active and approved.";
        return false;
    }

    bool match = false;
    if (!PasswordHasher::verifyPassword(currentPassword, users[uIdx].getPasswordHash(), match, errorMessage)) {
        return false;
    }
    if (!match) {
        errorMessage = "Current password is incorrect.";
        return false;
    }

    std::string newHash;
    if (!PasswordHasher::hashPassword(newPassword, newHash, errorMessage)) {
        return false;
    }

    const auto prevUsers = users;
    const auto prevStudents = students;
    const int pUsr = nextUserNum, pWrd = nextWardenNum, pStu = nextStudentNum;
    const bool pBoot = authBootstrapped;

    users[uIdx].setPasswordHash(newHash);
    return saveStateWithRollback(prevUsers, prevStudents, pUsr, pWrd, pStu, pBoot, errorMessage);
}

bool AuthManager::findStudentByStudentId(const std::string& studentId,
                                         StudentProfile& outProfile,
                                         PublicUserView& outAccount) const {
    std::size_t sIdx = 0;
    if (!studentIdIndex.find(studentId, sIdx)) {
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(students[sIdx].getUserId(), uIdx)) {
        return false;
    }
    outProfile = students[sIdx];
    outAccount = users[uIdx].toPublicView();
    return true;
}

bool AuthManager::findUserById(const std::string& userId, PublicUserView& outAccount) const {
    std::size_t uIdx = 0;
    if (!userIdIndex.find(userId, uIdx)) {
        return false;
    }
    outAccount = users[uIdx].toPublicView();
    return true;
}

bool AuthManager::isApprovedActiveStudent(const std::string& studentId) const {
    std::size_t sIdx = 0;
    if (!studentIdIndex.find(studentId, sIdx)) {
        return false;
    }
    std::size_t uIdx = 0;
    if (!userIdIndex.find(students[sIdx].getUserId(), uIdx)) {
        return false;
    }
    return users[uIdx].getRole() == "Student" && users[uIdx].canAuthenticate();
}

bool AuthManager::isApprovedActiveWarden(const std::string& wardenId) const {
    std::size_t uIdx = 0;
    if (!userIdIndex.find(wardenId, uIdx)) {
        return false;
    }
    return users[uIdx].getRole() == "Warden" && users[uIdx].canAuthenticate();
}

std::vector<StudentProfile> AuthManager::getPendingStudentProfiles() const {
    std::vector<StudentProfile> pending;
    for (const StudentProfile& sp : students) {
        std::size_t uIdx = 0;
        if (userIdIndex.find(sp.getUserId(), uIdx) &&
            users[uIdx].getApprovalStatus() == "Pending" &&
            users[uIdx].isActive()) {
            pending.push_back(sp);
        }
    }
    return pending;
}

std::vector<StudentProfile> AuthManager::getAllStudentProfiles() const {
    return students;
}

std::vector<PublicUserView> AuthManager::getAllPublicUsers() const {
    std::vector<PublicUserView> out;
    out.reserve(users.size());
    for (const UserAccount& u : users) {
        out.push_back(u.toPublicView());
    }
    return out;
}

void AuthManager::reserveLegacyIds(const std::vector<std::string>& legacyStudentIds,
                                   const std::vector<std::string>& legacyWardenIds) {
    auto extractSuffix = [](const std::string& id, const std::string& prefix) -> int {
        if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
            return 0;
        }
        long long val = 0;
        for (std::size_t i = prefix.size(); i < id.size(); ++i) {
            unsigned char ch = static_cast<unsigned char>(id[i]);
            if (!std::isdigit(ch) || val > 1000000000LL) return 0;
            val = val * 10 + (ch - '0');
        }
        return static_cast<int>(val);
    };

    for (const std::string& sid : legacyStudentIds) {
        if (isBlank(sid) || studentIdIndex.contains(sid)) continue;
        reservedStudentIds.insert(sid);
        int suf = extractSuffix(sid, "STU-");
        if (suf >= nextStudentNum) {
            nextStudentNum = suf + 1;
        }
    }
    for (const std::string& wid : legacyWardenIds) {
        if (isBlank(wid) || userIdIndex.contains(wid)) continue;
        reservedWardenIds.insert(wid);
        int suf = extractSuffix(wid, "WRD-");
        if (suf >= nextWardenNum) {
            nextWardenNum = suf + 1;
        }
    }
}

std::size_t AuthManager::countApprovedActiveStudents() const {
    std::size_t count = 0;
    for (const UserAccount& u : users) {
        if (u.getRole() == "Student" && u.canAuthenticate()) {
            ++count;
        }
    }
    return count;
}

std::size_t AuthManager::totalUsers() const { return users.size(); }
std::size_t AuthManager::totalStudents() const { return students.size(); }

void AuthManager::syncUsersToManagers(RoomManager* roomManager,
                                      LeaveManager* leaveManager,
                                      MessManager* messManager,
                                      RouteManager* routeManager) const {
    for (const UserAccount& u : users) {
        if (!u.isValid() || u.getApprovalStatus() == "Rejected") {
            continue;
        }
        if (u.getRole() == "Warden") {
            if (roomManager) roomManager->registerKnownWarden(u.getUserId());
            if (leaveManager) leaveManager->registerKnownWarden(u.getUserId());
            if (messManager) messManager->registerKnownWarden(u.getUserId());
            if (routeManager) routeManager->registerKnownWarden(u.getUserId());
        } else if (u.getRole() == "Student" && u.getApprovalStatus() == "Approved") {
            std::size_t sIdx = 0;
            if (userIdToStudentIndex.find(u.getUserId(), sIdx)) {
                const std::string& sid = students[sIdx].getStudentId();
                if (roomManager) roomManager->registerKnownStudent(sid);
                if (leaveManager) leaveManager->registerKnownStudent(sid);
                if (messManager) messManager->registerKnownStudent(sid);
            }
        }
    }
}
