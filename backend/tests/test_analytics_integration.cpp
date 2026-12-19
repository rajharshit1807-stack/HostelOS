#include <cassert>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include "managers/HostelBackend.h"
#include "storage/CsvUtils.h"

namespace fs = std::filesystem;

static bool approxEqual(double a, double b, double eps = 0.01) {
    return std::fabs(a - b) <= eps;
}

int main() {
    const std::string testDir = "backend/tests/tmp_analytics_integration_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::string err;
    std::time_t t0 = 0;
    assert(CsvUtils::parseIsoUtc("2026-12-17T01:00:00Z", t0)); // 06:30 IST

    // 1. Empty dataset analytics & division-by-zero / N/A check + full 7-module workflow
    {
        HostelBackend backend(testDir);
        assert(backend.initialize(err, t0));
        assert(backend.canRegisterInitialWarden());

        // Student registration BEFORE initial Warden setup MUST be rejected & MUST NOT lock out bootstrap
        std::string earlyU, earlyS;
        BackendStatus earlyReg = backend.registerStudent("Early", "2025EARLY", "PassStudent#0", "", earlyU, earlyS, t0 + 1);
        assert(!earlyReg.ok && backend.canRegisterInitialWarden());

        std::string wrdId;
        assert(backend.registerInitialWarden("Dr. Sunita Rao", "WardenMaster#1", wrdId, t0).ok);
        AuthSession wrdSess;
        assert(backend.login(wrdId, "WardenMaster#1", wrdSess, t0 + 10, 86400).ok);

        // Empty dataset checks -> no NaN, N/A exported via Warden-authorized facade
        HostelOverview emptyOv;
        assert(backend.getHostelOverview(wrdSess.token, emptyOv, t0 + 20).ok);
        assert(!emptyOv.hasOccupancyRate && !emptyOv.hasMessParticipationRate);
        assert(emptyOv.totalComplaints == 0 && emptyOv.occupiedBeds == 0);
        std::string emptyOvCsv;
        assert(backend.exportHostelOverviewCsv(wrdSess.token, emptyOv, emptyOvCsv, t0 + 20).ok);
        assert(emptyOvCsv.find("N/A") != std::string::npos);

        ComplaintAnalytics emptyCmp;
        assert(backend.getComplaintAnalytics(wrdSess.token, 0, 0, "", "", "", emptyCmp, t0 + 20).ok);
        assert(!emptyCmp.hasResolutionRate && !emptyCmp.hasMeanResolutionMinutes && !emptyCmp.hasOnTimeResolutionRate);
        std::string emptyCmpCsv;
        assert(backend.exportComplaintAnalyticsCsv(wrdSess.token, emptyCmp, emptyCmpCsv, t0 + 20).ok);
        assert(emptyCmpCsv.find("N/A") != std::string::npos);

        RoomAnalytics emptyRm;
        assert(backend.getRoomAnalytics(wrdSess.token, emptyRm, t0 + 20).ok);
        assert(!emptyRm.hasOccupancyRate && emptyRm.totalRooms == 0);

        // Setup Campus Graph & Blocks/Rooms
        std::string nMaint, nJunc, nBlkA, blkA, blkB, rm1, rm2;
        assert(backend.addCampusNode(wrdSess.token, "Maintenance Office", "Maintenance", nMaint, t0 + 30).ok);
        assert(backend.addCampusNode(wrdSess.token, "Central Chowk", "Junction", nJunc, t0 + 31).ok);
        assert(backend.addCampusNode(wrdSess.token, "Hostel Block A", "Hostel", nBlkA, t0 + 32).ok);
        assert(backend.addCampusEdge(wrdSess.token, nMaint, nJunc, 100, t0 + 33).ok);
        assert(backend.addCampusEdge(wrdSess.token, nJunc, nBlkA, 150, t0 + 34).ok);

        assert(backend.createBlock(wrdSess.token, "Block A", blkA, t0 + 35).ok);
        assert(backend.linkBlockToCampusNode(wrdSess.token, blkA, nBlkA, t0 + 36).ok);
        assert(backend.createBlock(wrdSess.token, "Block B", blkB, t0 + 37).ok);
        assert(backend.createRoom(wrdSess.token, blkA, "101", 1, rm1, t0 + 38).ok); // Capacity = 1
        assert(backend.createRoom(wrdSess.token, blkB, "201", 2, rm2, t0 + 39).ok); // Capacity = 2

        // Register two students
        std::string u1, s1, u2, s2;
        assert(backend.registerStudent("Rohan Verma", "2025ME001", "PassStudent#1", rm1, u1, s1, t0 + 40).ok);
        assert(backend.registerStudent("Sneha Iyer", "2025EC002", "PassStudent#2", rm1, u2, s2, t0 + 41).ok);

        // Approve s1 paired with rm1 (fills rm1)
        std::string alloc1, alloc2;
        assert(backend.reviewStudentRegistration(wrdSess.token, s1, true, rm1, alloc1, t0 + 45).ok);
        assert(alloc1 == "ALLOC-1001");

        // Attempting to approve s2 paired with FULL rm1 MUST fail AND roll back s2 to Pending!
        BackendStatus failedPair = backend.reviewStudentRegistration(wrdSess.token, s2, true, rm1, alloc2, t0 + 46);
        assert(!failedPair.ok);
        AuthSession tmpDenied;
        assert(!backend.login(s2, "PassStudent#2", tmpDenied, t0 + 47).ok); // Still Pending -> blocked!

        // Approve s2 WITHOUT room, verify s2 can log in & browse rooms, but CANNOT submit complaint while unallocated
        assert(backend.reviewStudentRegistration(wrdSess.token, s2, true, "", alloc2, t0 + 48).ok);
        AuthSession s1Sess, s2Sess;
        assert(backend.login("2025ME001", "PassStudent#1", s1Sess, t0 + 50, 86400).ok);
        assert(backend.login("2025EC002", "PassStudent#2", s2Sess, t0 + 51, 86400).ok);

        std::string badCmp;
        BackendStatus unallocCmp = backend.submitComplaint(s2Sess.token, "Electrical", "Faulty tubelight",
                                                           "Need room first", badCmp, t0 + 52);
        assert(!unallocCmp.ok && unallocCmp.httpStatus == 403);

        // Verify authenticated Student gets read-only access to Campus Graph & Shortest Route,
        // but is FORBIDDEN (403) from campus mutations, complaint routing, Analytics & CSV Exports
        std::vector<CampusNode> gNodes;
        std::vector<CampusEdge> gEdges;
        ShortestPathResult stuRoute;
        std::string deniedNodeId;
        HostelOverview deniedOv;
        std::string deniedCsv;
        assert(backend.getCampusGraph(s1Sess.token, gNodes, gEdges, t0 + 55).ok);
        assert(gNodes.size() >= 2);
        assert(backend.findShortestRoute(s1Sess.token, nMaint, nBlkA, stuRoute, t0 + 55).ok);
        assert(stuRoute.reachable);
        assert(backend.addCampusNode(s1Sess.token, "Illegal", "Other", deniedNodeId, t0 + 55).httpStatus == 403);
        assert(backend.addCampusEdge(s1Sess.token, nMaint, nBlkA, 50, t0 + 55).httpStatus == 403);
        assert(backend.removeCampusNode(s1Sess.token, nBlkA, t0 + 55).httpStatus == 403);
        assert(backend.removeCampusEdge(s1Sess.token, nMaint, nBlkA, t0 + 55).httpStatus == 403);
        assert(backend.getHostelOverview(s1Sess.token, deniedOv, t0 + 55).httpStatus == 403);
        assert(backend.exportHostelOverviewCsv(s1Sess.token, deniedOv, deniedCsv, t0 + 55).httpStatus == 403);

        // Verify PublicUserView profile returns safely without exposing passwordHash
        PublicUserView selfPub;
        StudentProfile selfStu;
        bool hasSelfStu = false;
        assert(backend.getOwnProfile(s1Sess.token, selfPub, selfStu, hasSelfStu, t0 + 55).ok);
        assert(selfPub.role == "Student" && hasSelfStu && selfStu.getStudentId() == s1);

        // Allocate s2 to rm2 cleanly -> now s2 can file complaints!
        assert(backend.allocateStudent(wrdSess.token, s2, rm2, alloc2, t0 + 60).ok);

        // Complaints + Routing to complaint's hostel block
        std::string cmp1, cmp2;
        assert(backend.submitComplaint(s1Sess.token, "Electrical", "Short circuit",
                                       "Sparks near socket", cmp1, t0 + 100).ok);
        assert(backend.submitComplaint(s2Sess.token, "Electrical", "Faulty tubelight",
                                       "Flickering", cmp2, t0 + 200).ok);

        ShortestPathResult maintRoute;
        assert(backend.findRouteToComplaintBlock(wrdSess.token, nMaint, cmp1, maintRoute, t0 + 210).ok);
        assert(maintRoute.reachable && maintRoute.totalDistanceMetres == 250);
        assert(maintRoute.path.size() == 3 && maintRoute.path[2].nodeId == nBlkA);

        // Resolve cmp1 in 20 minutes -> update statistics
        assert(backend.updateComplaintStatus(wrdSess.token, cmp1, "In Progress", "", t0 + 300).ok);
        assert(backend.updateComplaintStatus(wrdSess.token, cmp1, "Resolved", "Replaced MCB", t0 + 1300).ok); // 1200s = 20 mins

        // Mess opt-out + Leave covering a meal on 2026-12-19
        std::time_t dep = 0, ret = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-19T00:00:00Z", dep)); // 05:30 IST (before 07:30 Breakfast)
        assert(CsvUtils::parseIsoUtc("2026-12-19T05:00:00Z", ret)); // 10:30 IST (covers Breakfast 07:30, before Lunch 12:30)
        std::string lv1;
        assert(backend.submitLeave(s2Sess.token, dep, ret, "Morning appointment", lv1, t0 + 1400).ok);
        assert(backend.decideLeave(wrdSess.token, lv1, true, "Approved", t0 + 1450).ok);
        assert(backend.optOutMeal(s1Sess.token, "2026-12-19", "Lunch", t0 + 1500).ok);

        // Verify Analytics calculations
        ComplaintAnalytics cStats;
        assert(backend.getComplaintAnalytics(wrdSess.token, 0, 0, "", "", "", cStats, t0 + 1600).ok);
        assert(cStats.totalComplaints == 2 && cStats.resolvedComplaints == 1 && cStats.pendingComplaints == 1);
        assert(cStats.p1Count == 1 && cStats.p3Count == 1);
        assert(cStats.hasResolutionRate && approxEqual(cStats.resolutionRatePercent, 50.0));
        assert(cStats.hasMeanResolutionMinutes && approxEqual(cStats.meanResolutionMinutes, 20.0));
        assert(cStats.hasOnTimeResolutionRate && approxEqual(cStats.onTimeResolutionRatePercent, 100.0));
        assert(cStats.categoryBreakdown.size() == 1 && cStats.categoryBreakdown[0].category == "Electrical");

        RoomAnalytics rStats;
        assert(backend.getRoomAnalytics(wrdSess.token, rStats, t0 + 1600).ok);
        assert(rStats.totalRooms == 2 && rStats.totalActiveCapacity == 3);
        assert(rStats.occupiedBeds == 2 && rStats.availableBeds == 1);
        assert(rStats.fullyOccupiedRooms == 1 && rStats.partiallyOccupiedRooms == 1 && rStats.vacantRooms == 0);
        assert(rStats.hasOccupancyRate && approxEqual(rStats.occupancyRatePercent, 66.67));

        MessAnalytics mStats;
        assert(backend.getMessAnalytics(wrdSess.token, "2026-12-19", "2026-12-19", mStats, t0 + 1600).ok);
        assert(mStats.mealRows.size() == 3);
        // Breakfast: s2 on leave -> 1 expected out of 2 (50%)
        assert(mStats.mealRows[0].meal == "Breakfast" && mStats.mealRows[0].expectedAttending == 1 &&
               mStats.mealRows[0].leaveExclusions == 1 && approxEqual(mStats.mealRows[0].participationRatePercent, 50.0));
        // Lunch: s1 manual opt-out -> 1 expected out of 2 (50%)
        assert(mStats.mealRows[1].meal == "Lunch" && mStats.mealRows[1].expectedAttending == 1 &&
               mStats.mealRows[1].manualOptOuts == 1);
        // Dinner: both attending -> 2 expected out of 2 (100%)
        assert(mStats.mealRows[2].meal == "Dinner" && mStats.mealRows[2].expectedAttending == 2);

        LeaveAnalytics lStats;
        assert(backend.getLeaveAnalytics(wrdSess.token, 0, 0, lStats, t0 + 1600).ok);
        assert(lStats.totalRequests == 1 && lStats.approvedRequests == 1 &&
               lStats.currentlyOnApprovedLeave == 0 && lStats.upcomingApprovedLeaves == 1);

        HostelOverview ov;
        assert(backend.getHostelOverview(wrdSess.token, ov, t0 + 1600).ok);
        assert(ov.totalApprovedActiveStudents == 2 && ov.pendingStudentRegistrations == 0);
        assert(ov.occupiedBeds == 2 && ov.pendingComplaints == 1 && ov.criticalActiveComplaints == 0);

        // Formula-safe export test via Warden-authorized facade
        std::string messCsv;
        assert(backend.exportMessAnalyticsCsv(wrdSess.token, mStats, messCsv, t0 + 1600).ok);
        assert(messCsv.find("Live Estimated Planned Demand") != std::string::npos);

        std::vector<PublicUserView> allPubUsers;
        assert(backend.getAllUsers(wrdSess.token, allPubUsers, t0 + 1600).ok);
        assert(allPubUsers.size() == 3);
    }

    // 2. Restart survival & pre-restart session token invalidation
    {
        HostelBackend restarted(testDir);
        assert(restarted.initialize(err, t0 + 2000));
        assert(!restarted.canRegisterInitialWarden());

        AuthSession wrdSess;
        assert(restarted.login("WRD-101", "WardenMaster#1", wrdSess, t0 + 2010, 86400).ok);
        ComplaintAnalytics afterRestart;
        assert(restarted.getComplaintAnalytics(wrdSess.token, 0, 0, "", "", "", afterRestart, t0 + 2020).ok);
        assert(afterRestart.totalComplaints == 2 && afterRestart.resolvedComplaints == 1);
    }

    // 3. Existing Day 5 record compatibility + legacy student/warden ID collision prevention
    {
        const std::string legacyDir = "backend/tests/tmp_legacy_compat";
        fs::remove_all(legacyDir, ec);
        std::string legacyCmpId;
        {
            ComplaintManager oldCmp(legacyDir);
            RoomManager oldRm(legacyDir);
            LeaveManager oldLv(legacyDir);
            MessManager oldMess(legacyDir);
            oldRm.registerKnownWarden("WRD-101");
            oldRm.registerKnownStudent("STU-101");
            oldRm.registerKnownStudent("STU-102");
            oldLv.registerKnownWarden("WRD-101");
            oldLv.registerKnownStudent("STU-101");
            oldLv.registerKnownStudent("STU-102");
            oldMess.registerKnownWarden("WRD-101");
            oldMess.registerKnownStudent("STU-101");
            oldMess.registerKnownStudent("STU-102");
            assert(oldCmp.initialize(err) && oldRm.initialize(err) &&
                   oldLv.initialize(err) && oldMess.initialize(oldRm, oldLv, err, t0));

            std::string bId, rId, a1, a2, lvId;
            assert(oldRm.createBlock("WRD-101", "Block A", bId, err));
            assert(oldRm.createRoom("WRD-101", bId, "101", 2, rId, err));
            assert(oldRm.allocateStudent("WRD-101", "STU-101", rId, a1, err, t0));
            assert(oldRm.allocateStudent("WRD-101", "STU-102", rId, a2, err, t0));
            assert(oldCmp.registerComplaint("STU-101", "Block A - 101", "Cleaning",
                                            "Routine room cleaning", "Legacy complaint", legacyCmpId, err, t0));
            assert(oldCmp.updateComplaintStatus("WRD-101", legacyCmpId, "In Progress", "", err, t0 + 5));
            assert(oldLv.submitLeave("STU-102", t0 + 86400, t0 + 172800, "Legacy leave", lvId, err, t0 + 10));
            assert(oldMess.optOutMeal("STU-102", "2026-12-19", "Dinner", err, t0 + 15));
        }

        // Now boot Day 6 HostelBackend on top of legacy Day 5 directory!
        HostelBackend upgraded(legacyDir);
        assert(upgraded.initialize(err, t0 + 100));
        assert(upgraded.canRegisterInitialWarden()); // Clean Day 6 warden setup runs once

        // Student self-registration BEFORE initial Warden setup MUST be blocked
        std::string blockedU, blockedS;
        assert(!upgraded.registerStudent("Blocked Early", "2025BLK01", "StrongPass#1", "", blockedU, blockedS, t0 + 105).ok);
        assert(upgraded.canRegisterInitialWarden());

        // Legacy WRD-101 was referenced -> initial Warden gets WRD-102 (no collision)
        std::string wrdId;
        assert(upgraded.registerInitialWarden("Upgrade Warden", "WardenUpgrade#1", wrdId, t0 + 110).ok);
        assert(wrdId == "WRD-102");
        AuthSession wrdSess;
        assert(upgraded.login(wrdId, "WardenUpgrade#1", wrdSess, t0 + 120, 86400).ok);

        std::vector<Complaint> legacyCmps;
        assert(upgraded.getAllComplaints(wrdSess.token, legacyCmps, t0 + 130).ok);
        assert(legacyCmps.size() == 1 && legacyCmps[0].getStudentId() == "STU-101");
        RoomAnalytics legacyRoomStats;
        assert(upgraded.getRoomAnalytics(wrdSess.token, legacyRoomStats, t0 + 130).ok);
        assert(legacyRoomStats.occupiedBeds == 2); // Legacy allocations preserved!

        // Newly registered student MUST NOT receive STU-101 or STU-102 -> gets STU-103
        std::string newU, newS, ignoredAlloc;
        assert(upgraded.registerStudent("Fresh Student", "2025NEW01", "FreshPass#123", "", newU, newS, t0 + 140).ok);
        assert(newS == "STU-103");
        assert(upgraded.reviewStudentRegistration(wrdSess.token, newS, true, "", ignoredAlloc, t0 + 150).ok);

        AuthSession newSess;
        assert(upgraded.login("2025NEW01", "FreshPass#123", newSess, t0 + 160, 86400).ok);

        // Prove new student cannot inherit ANY legacy STU-101 / STU-102 records!
        bool hasRoom = true;
        std::string rmDisplay, rmOutId;
        assert(upgraded.getOwnActiveRoomDisplay(newSess.token, hasRoom, rmDisplay, rmOutId, t0 + 165).ok);
        assert(!hasRoom && rmOutId.empty());

        std::vector<Complaint> newStuCmps;
        assert(upgraded.getOwnComplaints(newSess.token, newStuCmps, t0 + 165).ok);
        assert(newStuCmps.empty());
        Complaint deniedCmp;
        std::vector<ComplaintEvent> deniedHist;
        assert(!upgraded.findOwnComplaint(newSess.token, legacyCmpId, deniedCmp, deniedHist, t0 + 165).ok);

        std::vector<LeaveRequest> newStuLeaves;
        assert(upgraded.getOwnLeaves(newSess.token, newStuLeaves, t0 + 165).ok);
        assert(newStuLeaves.empty());

        std::vector<MealPreference> newStuPrefs;
        assert(upgraded.getOwnMealPreferences(newSess.token, newStuPrefs, t0 + 165).ok);
        assert(newStuPrefs.empty());

        fs::remove_all(legacyDir, ec);
    }

    // 4. Propagate finalizeDueMealCounts() errors cleanly instead of returning stale 200 OK
    {
        HostelBackend messErrBackend(testDir);
        assert(messErrBackend.initialize(err, t0 + 2100));
        AuthSession wrdSess;
        assert(messErrBackend.login("WRD-101", "WardenMaster#1", wrdSess, t0 + 2110, 86400).ok);

        messErrBackend.setMessFaultInjectionForTesting(true, false);
        const std::time_t laterDue = t0 + 86400; // Crosses Lunch/Dinner/next-Breakfast cutoffs
        MealDemandSummary mSum;
        std::vector<MealCountRecord> mCounts;
        std::string mCsv;
        MessAnalytics mAna;
        HostelOverview ovAna;
        BackendStatus s1 = messErrBackend.getMealDemandSummary(wrdSess.token, "2026-12-18", "Breakfast", mSum, laterDue);
        BackendStatus s2 = messErrBackend.getFinalizedMealCounts(wrdSess.token, "", "", "", mCounts, mCsv, laterDue);
        BackendStatus s3 = messErrBackend.getMessAnalytics(wrdSess.token, "2026-12-17", "2026-12-18", mAna, laterDue);
        BackendStatus s4 = messErrBackend.getHostelOverview(wrdSess.token, ovAna, laterDue);
        assert(!s1.ok && s1.httpStatus == 500);
        assert(!s2.ok && s2.httpStatus == 500);
        assert(!s3.ok && s3.httpStatus == 500);
        assert(!s4.ok && s4.httpStatus == 500);

        messErrBackend.setMessFaultInjectionForTesting(false, false);
        assert(messErrBackend.getHostelOverview(wrdSess.token, ovAna, laterDue).ok);
    }

    // 5. Fault-injection recovery for paired Student approval + initial Room allocation
    {
        const std::string pairDir = "backend/tests/tmp_pair_fault_data";
        fs::remove_all(pairDir, ec);
        {
            HostelBackend pb(pairDir);
            assert(pb.initialize(err, t0));
            std::string wrdId, blkId, rmId, uA, sA, uB, sB, allocOut;
            assert(pb.registerInitialWarden("Warden Pair", "WardenPair#1", wrdId, t0).ok);
            AuthSession wrdSess;
            assert(pb.login(wrdId, "WardenPair#1", wrdSess, t0 + 5, 86400).ok);
            assert(pb.createBlock(wrdSess.token, "Block P", blkId, t0 + 10).ok);
            assert(pb.createRoom(wrdSess.token, blkId, "101", 2, rmId, t0 + 12).ok);
            assert(pb.registerStudent("Student A", "2025PA01", "PairPass#1", rmId, uA, sA, t0 + 15).ok);
            assert(pb.registerStudent("Student B", "2025PB02", "PairPass#2", rmId, uB, sB, t0 + 16).ok);

            // Case A: Write failure during Room allocation rolls approval back to Pending
            pb.setRoomFaultInjectionForTesting(true, false);
            BackendStatus failWrite = pb.reviewStudentRegistration(wrdSess.token, sA, true, rmId, allocOut, t0 + 20);
            assert(!failWrite.ok);
            pb.setRoomFaultInjectionForTesting(false, false);

            AuthSession deniedA;
            assert(!pb.login(sA, "PairPass#1", deniedA, t0 + 25).ok); // Rolled back to Pending
            RoomAnalytics rAfterWriteFail;
            assert(pb.getRoomAnalytics(wrdSess.token, rAfterWriteFail, t0 + 25).ok);
            assert(rAfterWriteFail.occupiedBeds == 0 && rAfterWriteFail.availableBeds == 2);

            // Case B: Auth write failure after Room allocation succeeds must release the bed & leave Pending
            pb.setAuthFaultInjectionForTesting(true);
            BackendStatus failAuthWrite = pb.reviewStudentRegistration(wrdSess.token, sA, true, rmId, allocOut, t0 + 28);
            assert(!failAuthWrite.ok && allocOut.empty());
            pb.setAuthFaultInjectionForTesting(false);
            AuthSession deniedAuthA;
            assert(!pb.login(sA, "PairPass#1", deniedAuthA, t0 + 29).ok);
            assert(pb.getRoomAnalytics(wrdSess.token, rAfterWriteFail, t0 + 29).ok);
            assert(rAfterWriteFail.occupiedBeds == 0 && rAfterWriteFail.availableBeds == 2);

            // Case C: Mid-commit crash during Room allocation leaves student Pending & recoverable journal
            pb.setRoomFaultInjectionForTesting(false, true);
            BackendStatus failCrash = pb.reviewStudentRegistration(wrdSess.token, sB, true, rmId, allocOut, t0 + 30);
            assert(!failCrash.ok);
            pb.setRoomFaultInjectionForTesting(false, false);
            assert(fs::exists(pairDir + "/.room_commit_journal"));
            AuthSession deniedB;
            assert(!pb.login(sB, "PairPass#2", deniedB, t0 + 35).ok); // Still Pending on users.csv!
        }

        // Restart backend -> automatic journal recovery cleans up partial room commit & keeps state consistent
        {
            HostelBackend recovered(pairDir);
            assert(recovered.initialize(err, t0 + 50));
            assert(!fs::exists(pairDir + "/.room_commit_journal"));

            AuthSession deniedB, wrdSess;
            assert(!recovered.login("STU-102", "PairPass#2", deniedB, t0 + 55).ok);
            assert(recovered.login("WRD-101", "WardenPair#1", wrdSess, t0 + 60, 86400).ok);
            RoomAnalytics rRecovered;
            assert(recovered.getRoomAnalytics(wrdSess.token, rRecovered, t0 + 65).ok);
            assert(rRecovered.occupiedBeds == 0 && rRecovered.availableBeds == 2);

            std::vector<RoomAvailabilityView> rms;
            assert(recovered.getPublicRooms(wrdSess.token, false, "", "", 0, rms, t0 + 70).ok && rms.size() == 1);
            std::string cleanAlloc;
            assert(recovered.reviewStudentRegistration(wrdSess.token, "STU-102", true, rms[0].roomId, cleanAlloc, t0 + 75).ok);
            assert(cleanAlloc == "ALLOC-1002"); // ALLOC-1001 was compensated & vacated during Case B
            AuthSession okB;
            assert(recovered.login("STU-102", "PairPass#2", okB, t0 + 80, 86400).ok);
        }
        fs::remove_all(pairDir, ec);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_ANALYTICS_AND_INTEGRATION_TESTS_PASSED\n";
    return 0;
}
