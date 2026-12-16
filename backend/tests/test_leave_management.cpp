#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "managers/ComplaintManager.h"
#include "managers/LeaveManager.h"
#include "managers/MessManager.h"
#include "managers/RoomManager.h"
#include "models/LeaveRequest.h"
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
    const std::string testDir = "backend/tests/tmp_leave_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::string err;
    std::time_t t0 = 0;
    assert(CsvUtils::parseIsoUtc("2026-12-16T08:00:00Z", t0));

    // 1. Clean startup & PRD header check + coexistence with Room allocation
    {
        RoomManager roomMgr(testDir);
        LeaveManager leaveMgr(testDir);
        assert(roomMgr.initialize(err));
        assert(leaveMgr.initialize(err));
        assert(leaveMgr.totalLeaves() == 0);
        assert(leaveMgr.pendingCount() == 0);

        std::string blkId, rmId, allocId;
        assert(roomMgr.createBlock("WRD-01", "Block A", blkId, err));
        assert(roomMgr.createRoom("WRD-01", blkId, "101", 2, rmId, err));
        assert(roomMgr.allocateStudent("WRD-01", "STU-101", rmId, allocId, err, t0));

        // 2. Reject invalid student/reason/timestamps/intervals
        std::string badId;
        assert(!leaveMgr.submitLeave("STU-999", t0 + 3600, t0 + 7200, "Home", badId, err, t0));
        assert(!leaveMgr.submitLeave("STU-101", t0 + 3600, t0 + 3600, "Home", badId, err, t0));
        assert(!leaveMgr.submitLeave("STU-101", t0 + 7200, t0 + 3600, "Home", badId, err, t0));
        assert(!leaveMgr.submitLeave("STU-101", 0, t0 + 3600, "Home", badId, err, t0));
        assert(!leaveMgr.submitLeave("STU-101", t0 + 3600, t0 + 7200, "   ", badId, err, t0));

        // 3. Submit LV-1001 & LV-1002 (equal createdAt tests numeric ID tie-break in FIFO queue!)
        std::string lv1, lv2, lv3;
        assert(leaveMgr.submitLeave("STU-101", t0 + 86400, t0 + 172800, "Family event", lv1, err, t0 + 10));
        assert(lv1 == "LV-1001");
        assert(leaveMgr.submitLeave("STU-102", t0 + 86400, t0 + 172800, "Medical visit", lv2, err, t0 + 10));
        assert(lv2 == "LV-1002");

        // Reject overlapping pending request for STU-101; allow back-to-back [t0+172800, t0+200000)
        assert(!leaveMgr.submitLeave("STU-101", t0 + 100000, t0 + 200000, "Overlap", badId, err, t0 + 20));
        assert(leaveMgr.submitLeave("STU-101", t0 + 172800, t0 + 200000, "Adjacent trip", lv3, err, t0 + 20));
        assert(lv3 == "LV-1003");

        // 4. Editing Pending leave preserves createdAt & FIFO position (LV-1001 before LV-1002 before LV-1003)
        assert(!leaveMgr.editPendingLeave("STU-102", lv1, t0 + 90000, t0 + 160000, "Hijack", err, t0 + 30));
        assert(!leaveMgr.editPendingLeave("STU-101", lv1, t0 + 90000, t0 + 180000, "Overlaps LV-1003", err, t0 + 30));
        assert(leaveMgr.editPendingLeave("STU-101", lv1, t0 + 90000, t0 + 172000, "Updated trip", err, t0 + 30));

        std::vector<LeaveRequest> fifo = leaveMgr.getPendingLeavesFifo();
        assert(fifo.size() == 3);
        assert(fifo[0].getLeaveId() == "LV-1001" && fifo[0].getReason() == "Updated trip");
        assert(fifo[0].getCreatedAt() == t0 + 10 && fifo[0].getUpdatedAt() == t0 + 30);
        assert(fifo[1].getLeaveId() == "LV-1002");
        assert(fifo[2].getLeaveId() == "LV-1003");

        // 5. Reject without reason fails; cancel ownership enforced; cancel LV-1003 succeeds
        assert(!leaveMgr.decideLeave("WRD-01", lv1, false, "   ", err, t0 + 40));
        assert(!leaveMgr.cancelLeave("STU-102", lv3, err, t0 + 40));
        assert(leaveMgr.cancelLeave("STU-101", lv3, err, t0 + 40));

        // 6. Approve LV-1001 -> verify room allocation remains intact & cannot edit/cancel Approved
        assert(!leaveMgr.decideLeave("WRD-99", lv1, true, "OK", err, t0 + 50));
        assert(leaveMgr.decideLeave("WRD-01", lv1, true, "", err, t0 + 50));
        assert(roomMgr.hasActiveAllocation("STU-101")); // Leave never vacates room!
        assert(!leaveMgr.editPendingLeave("STU-101", lv1, t0 + 95000, t0 + 170000, "Late edit", err, t0 + 60));
        assert(!leaveMgr.cancelLeave("STU-101", lv1, err, t0 + 60));
        assert(!leaveMgr.decideLeave("WRD-01", lv1, false, "Re-decide", err, t0 + 60));

        // Scheduled active window check (half-open [departureAt, returnAt))
        assert(leaveMgr.getScheduledActiveLeaves(t0 + 90000).size() == 1);
        assert(leaveMgr.getScheduledActiveLeaves(t0 + 172000).empty());

        // Student ownership privacy
        LeaveRequest tmp;
        std::vector<LeaveRequest> myLeaves;
        assert(!leaveMgr.findLeaveForStudent("STU-102", lv1, tmp, err));
        assert(!leaveMgr.getStudentLeaves("STU-102", "STU-101", myLeaves, err));
        assert(leaveMgr.getStudentLeaves("STU-101", "STU-101", myLeaves, err) && myLeaves.size() == 2);

        // Verify PRD 11-column header strictly (no actualDepartureAt / actualReturnAt)
        std::string csv = readRaw(testDir + "/leave_requests.csv");
        assert(csv.find("leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote") == 0);
        assert(csv.find("actualDepartureAt") == std::string::npos);
        assert(csv.find("actualReturnAt") == std::string::npos);
    }

    // 7. Restart persistence + FIFO preservation + simulated crash recovery
    {
        LeaveManager restarted(testDir);
        assert(restarted.initialize(err));
        assert(restarted.totalLeaves() == 3);
        assert(restarted.pendingCount() == 1);
        std::vector<LeaveRequest> pending = restarted.getPendingLeavesFifo();
        assert(pending.size() == 1 && pending[0].getLeaveId() == "LV-1002");

        // Reject LV-1002 with mandatory note; then submit LV-1004 to prove nextLeaveNum persisted
        assert(restarted.decideLeave("WRD-01", "LV-1002", false, "Exam scheduled on campus", err, t0 + 70));
        std::string lv4;
        assert(restarted.submitLeave("STU-103", t0 + 300000, t0 + 350000, "Conference", lv4, err, t0 + 80));
        assert(lv4 == "LV-1004");

        // Mid-commit crash recovery must roll back LV-1005 and preserve Room keys in settings.csv
        restarted.setSimulateMidCommitCrash(true);
        std::string failedLv;
        assert(!restarted.submitLeave("STU-103", t0 + 400000, t0 + 450000, "Crash test", failedLv, err, t0 + 90));
        restarted.setSimulateMidCommitCrash(false);
        assert(fs::exists(testDir + "/.leave_commit_journal"));

        LeaveManager recovered(testDir);
        assert(recovered.initialize(err));
        assert(!fs::exists(testDir + "/.leave_commit_journal"));
        assert(recovered.totalLeaves() == 4);
        std::string settings = readRaw(testDir + "/settings.csv");
        assert(settings.find("nextBlockNum,102") != std::string::npos);
    }

    // 8. Malformed CSV & inconsistent timestamps / actors rejected without overwrite
    {
        std::string orig = readRaw(testDir + "/leave_requests.csv");
        writeRaw(testDir + "/leave_requests.csv", "");
        LeaveManager broken(testDir);
        assert(!broken.initialize(err));
        assert(readRaw(testDir + "/leave_requests.csv").empty());

        // Reject decidedAt > updatedAt
        writeRaw(testDir + "/leave_requests.csv",
                 "leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote\n"
                 "LV-1001,STU-101,2026-12-17T06:00:00Z,2026-12-18T12:00:00Z,Trip,Approved,2026-12-15T10:00:00Z,2026-12-16T02:00:00Z,2026-12-16T03:00:00Z,WRD-01,OK\n");
        assert(!broken.initialize(err));

        // Reject Cancelled leave with decidedBy != studentId
        writeRaw(testDir + "/leave_requests.csv",
                 "leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote\n"
                 "LV-1001,STU-101,2026-12-17T06:00:00Z,2026-12-18T12:00:00Z,Trip,Cancelled,2026-12-15T10:00:00Z,2026-12-16T02:00:00Z,2026-12-16T02:00:00Z,WRD-01,Cancelled\n");
        assert(!broken.initialize(err));

        // Reject Approved leave decided by non-warden actor
        writeRaw(testDir + "/leave_requests.csv",
                 "leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote\n"
                 "LV-1001,STU-101,2026-12-17T06:00:00Z,2026-12-18T12:00:00Z,Trip,Approved,2026-12-15T10:00:00Z,2026-12-16T02:00:00Z,2026-12-16T02:00:00Z,STU-102,Self approved\n");
        assert(!broken.initialize(err));

        writeRaw(testDir + "/leave_requests.csv", orig);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_LEAVE_MANAGEMENT_TESTS_PASSED\n";
    return 0;
}
