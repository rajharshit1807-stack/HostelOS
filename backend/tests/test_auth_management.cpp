#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include "managers/AuthManager.h"
#include "managers/RoomManager.h"
#include "security/PasswordHasher.h"
#include "storage/CsvUtils.h"

namespace fs = std::filesystem;

static std::string readRaw(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open());
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static void writeRaw(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
}

int main() {
    const std::string testDir = "backend/tests/tmp_auth_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::string err;
    std::time_t t0 = 0;
    assert(CsvUtils::parseIsoUtc("2026-12-17T08:00:00Z", t0));

    // 1. Argon2id hash unit checks (salted, >= 19 MiB, constant-time verify, parameter bounds)
    {
        std::string h1, h2;
        assert(!PasswordHasher::hashPassword("short", h1, err));
        assert(!PasswordHasher::hashPassword("        ", h1, err));
        assert(PasswordHasher::hashPassword("StrongPass#2026", h1, err));
        assert(PasswordHasher::hashPassword("StrongPass#2026", h2, err));
        assert(h1 != h2); // Unique 16-byte CSPRNG salt per hash
        assert(h1.find("$argon2id$v=19$m=19456,t=3,p=1$") == 0);

        bool match = false;
        assert(PasswordHasher::verifyPassword("StrongPass#2026", h1, match, err) && match);
        assert(PasswordHasher::verifyPassword("WrongPass#2026", h1, match, err) && !match);

        // Weaker m=1024 parameter hash must fail verification validation cleanly
        assert(!PasswordHasher::verifyPassword("StrongPass#2026",
            "$argon2id$v=19$m=1024,t=3,p=1$AAAAAAAAAAAAAAAAAAAAAA$AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
            match, err));

        std::string tok1, tok2;
        assert(PasswordHasher::generateSessionToken(tok1, err));
        assert(PasswordHasher::generateSessionToken(tok2, err));
        assert(tok1.size() == 64 && tok2.size() == 64 && tok1 != tok2);
    }

    std::string wrd1, wrd2, u1, s1, u2, s2;
    {
        AuthManager auth(testDir);
        RoomManager roomMgr(testDir);
        assert(auth.initialize(err));
        assert(roomMgr.initialize(err));

        // Reject student registration BEFORE initial Warden setup (must not lock out bootstrap)
        std::string earlyU, earlyS;
        assert(!auth.registerStudent("Early Student", "2025CS000", "StudentPass#0", "", earlyU, earlyS, err, t0 + 5));
        assert(!auth.isAuthBootstrapped());
        assert(auth.canRegisterInitialWarden());

        // 2. First-Time Warden setup on clean install only
        assert(auth.canRegisterInitialWarden());
        assert(auth.registerInitialWarden("Dr. Meera Nair", "WardenSecret#1", wrd1, err, t0));
        assert(wrd1 == "WRD-101");
        assert(!auth.canRegisterInitialWarden());
        std::string secondInit;
        assert(!auth.registerInitialWarden("Rogue Admin", "RogueSecret#1", secondInit, err, t0 + 10));

        // Last active Warden protection + second Warden creation
        assert(!auth.setUserActive(wrd1, wrd1, false, &roomMgr, err));
        assert(auth.createWardenAccount(wrd1, "Dr. Vikram Rao", "WardenSecret#2", wrd2, err, t0 + 20));
        assert(wrd2 == "WRD-102");
        assert(auth.setUserActive(wrd1, wrd2, false, &roomMgr, err)); // Allowed because WRD-101 remains active
        assert(!auth.setUserActive(wrd1, wrd1, false, &roomMgr, err)); // Last active Warden protected!

        // 3. Student registration, Pending gating, duplicate rollNumber, approval & rejection
        assert(auth.registerStudent("Aarav Kumar", "2025CS101", "StudentPass#1", "", u1, s1, err, t0 + 30));
        assert(u1 == "USR-101" && s1 == "STU-101");
        assert(auth.registerStudent("Diya Shah", "2025CS102", "StudentPass#2", "", u2, s2, err, t0 + 40));
        assert(u2 == "USR-102" && s2 == "STU-102");

        // Case-insensitive duplicate roll number blocked
        std::string badU, badS;
        assert(!auth.registerStudent("Duplicate", "2025cs101", "AnotherPass#1", "", badU, badS, err, t0 + 50));

        // Pending student cannot log in
        AuthSession deniedSess;
        assert(!auth.login(s1, "StudentPass#1", deniedSess, err, t0 + 60));

        // Unauthorized student cannot approve registrations
        assert(!auth.reviewStudentRegistration(s1, s2, true, err));

        // Warden approves STU-101 and rejects STU-102
        assert(auth.reviewStudentRegistration(wrd1, s1, true, err));
        assert(auth.reviewStudentRegistration(wrd1, s2, false, err));
        assert(!auth.login(s2, "StudentPass#2", deniedSess, err, t0 + 70)); // Rejected blocked!

        // 4. Login by userId, studentId, rollNumber; session expiry, logout & forged token checks
        AuthSession stuSess;
        assert(auth.login("2025cs101", "StudentPass#1", stuSess, err, t0 + 80, 3600));
        assert(stuSess.valid && stuSess.role == "Student" && stuSess.studentId == s1 && stuSess.userId == u1);

        AuthSession checked;
        assert(auth.validateSession(stuSess.token, checked, err, t0 + 100));
        assert(!auth.validateSession("forged_token_abc", checked, err, t0 + 100));
        assert(!auth.validateSession(stuSess.token, checked, err, t0 + 80 + 3600)); // Expired!

        // Logout invalidates immediately
        assert(auth.logout(stuSess.token, err));
        assert(!auth.validateSession(stuSess.token, checked, err, t0 + 90));

        // 5. Account-level login throttling across all identifiers (userId, studentId, rollNumber)
        // Two failures with userId + two with studentId + one with rollNumber must lock the whole account
        assert(!auth.login(u1, "WrongPassword!", deniedSess, err, t0 + 200));
        assert(!auth.login(u1, "WrongPassword!", deniedSess, err, t0 + 201));
        assert(!auth.login(s1, "WrongPassword!", deniedSess, err, t0 + 202));
        assert(!auth.login(s1, "WrongPassword!", deniedSess, err, t0 + 203));
        assert(!auth.login("2025CS101", "WrongPassword!", deniedSess, err, t0 + 204));
        // Even the right password via ANY alias must be blocked during cooldown window
        assert(!auth.login(u1, "StudentPass#1", stuSess, err, t0 + 250));
        assert(!auth.login(s1, "StudentPass#1", stuSess, err, t0 + 251));
        assert(!auth.login("2025cs101", "StudentPass#1", stuSess, err, t0 + 252));
        // Succeeds after cooldown passes and resets counter cleanly
        assert(auth.login("2025cs101", "StudentPass#1", stuSess, err, t0 + 600, 3600));

        // Verify PublicUserView queries expose non-empty safe fields cleanly
        PublicUserView pubUser;
        StudentProfile pubProfile;
        bool hasStuProf = false;
        assert(auth.getOwnProfile(u1, pubUser, pubProfile, hasStuProf, err) && hasStuProf);
        assert(pubUser.userId == u1 && pubUser.role == "Student");
        std::vector<PublicUserView> allPub = auth.getAllPublicUsers();
        assert(allPub.size() == 4);

        // Bounded unknown-identifier throttle tracking (> 512 distinct bad logins stay capped)
        for (int i = 0; i < 600; ++i) {
            assert(!auth.login("nonexistent_user_" + std::to_string(i), "WrongPass!", deniedSess, err, t0 + 605));
        }
        assert(auth.unknownThrottleCountForTesting() <= 512);

        // 6. Own profile edit & password change
        assert(auth.updateOwnName(u1, "Aarav K. Sharma", err));
        assert(!auth.changePassword(u1, "WrongCurrent!", "NewStudentPass#9", err));
        assert(auth.changePassword(u1, "StudentPass#1", "NewStudentPass#9", err));
        assert(!auth.login(u1, "StudentPass#1", deniedSess, err, t0 + 610));
        assert(auth.login(u1, "NewStudentPass#9", stuSess, err, t0 + 620, 3600));

        // 7. Allocation-aware student deactivation protection
        auth.syncUsersToManagers(&roomMgr, nullptr, nullptr, nullptr);
        std::string blkId, rmId, allocId;
        assert(roomMgr.createBlock(wrd1, "Block A", blkId, err));
        assert(roomMgr.createRoom(wrd1, blkId, "101", 2, rmId, err));
        assert(roomMgr.allocateStudent(wrd1, s1, rmId, allocId, err, t0 + 630));
        assert(!auth.setUserActive(wrd1, u1, false, &roomMgr, err)); // Must reject while allocated!
        assert(roomMgr.removeStudentFromRoom(wrd1, s1, err, t0 + 640));
        assert(auth.setUserActive(wrd1, u1, false, &roomMgr, err));
        // Existing live token for deactivated user fails immediately!
        assert(!auth.validateSession(stuSess.token, checked, err, t0 + 650));

        // Verify passwordHash is never written plainly (no "NewStudentPass#9")
        std::string usersCsv = readRaw(testDir + "/users.csv");
        assert(usersCsv.find("NewStudentPass#9") == std::string::npos);
        assert(usersCsv.find("$argon2id$v=19$") != std::string::npos);
    }

    // 8. Restart persistence, crash recovery, and missing/corrupted users.csv refusal
    {
        AuthManager restarted(testDir);
        assert(restarted.initialize(err));
        assert(!restarted.canRegisterInitialWarden());
        assert(restarted.totalUsers() == 4 && restarted.totalStudents() == 2);

        AuthSession wrdSess;
        assert(restarted.login(wrd1, "WardenSecret#1", wrdSess, err, t0 + 700, 3600));

        // Mid-commit crash recovery
        restarted.setSimulateMidCommitCrash(true);
        std::string badU, badS;
        assert(!restarted.registerStudent("Crash Student", "2025CS999", "ValidPass#9", "", badU, badS, err, t0 + 710));
        restarted.setSimulateMidCommitCrash(false);
        assert(fs::exists(testDir + "/.user_commit_journal"));

        AuthManager recovered(testDir);
        assert(recovered.initialize(err));
        assert(!fs::exists(testDir + "/.user_commit_journal"));
        assert(recovered.totalUsers() == 4);

        // Removing users.csv after authBootstrapped=1 MUST fail startup cleanly and NEVER reopen initial setup!
        std::string savedUsers = readRaw(testDir + "/users.csv");
        fs::remove(testDir + "/users.csv", ec);
        AuthManager tamperedMissing(testDir);
        assert(!tamperedMissing.initialize(err));
        assert(!fs::exists(testDir + "/users.csv")); // Did NOT silently recreate!
        writeRaw(testDir + "/users.csv", savedUsers);

        // Corrupted users.csv rejected without overwriting
        writeRaw(testDir + "/users.csv", "");
        AuthManager tamperedCorrupt(testDir);
        assert(!tamperedCorrupt.initialize(err));
        assert(readRaw(testDir + "/users.csv").empty());
        writeRaw(testDir + "/users.csv", savedUsers);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_AUTH_MANAGEMENT_TESTS_PASSED\n";
    return 0;
}
