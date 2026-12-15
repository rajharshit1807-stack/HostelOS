#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "managers/ComplaintManager.h"

namespace fs = std::filesystem;

int main() {
    const std::string testDir = "backend/tests/tmp_manager_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    const std::time_t t0 = 1765800000;
    std::string err;

    {
        ComplaintManager mgr(testDir);
        assert(mgr.initialize(err));

        // 1. Empty complaint collection edge cases
        assert(mgr.totalComplaints() == 0);
        assert(mgr.getAllComplaints().empty());
        assert(mgr.getPrioritizedPendingComplaints().empty());
        assert(mgr.getApproachingDeadlineComplaints(t0).empty());
        assert(mgr.getEscalatedComplaints(t0).empty());
        std::string undoneId;
        assert(!mgr.undoLastStatusChange("WRD-01", "Nothing to undo", undoneId, err, t0));

        // 2. Invalid registrations rejected
        std::string id;
        assert(!mgr.registerComplaint("STU-101", "B-204", "Internet", "WiFi down", "No signal", false, id, err, t0));
        assert(!mgr.registerComplaint("STU-101", "B-204", "Electrical", "Faulty tubelight", "   ", false, id, err, t0));
        assert(mgr.totalComplaints() == 0);

        // 3. Register complaints with mixed priorities, recognised safety hazard without explicit flag, and unknown issue
        std::string id1, id2, id3, id4, id5;
        // CMP-1001: P4 Routine cleaning (goes to FIFO RoutineQueue)
        assert(mgr.registerComplaint("STU-101", "B-204", "Cleaning", "Routine room cleaning",
                                     "Dusty floor", false, id1, err, t0));
        assert(id1 == "CMP-1001");

        // CMP-1002: P3 Unknown issue (flagged for warden review, goes to PriorityHeap)
        assert(mgr.registerComplaint("STU-102", "A-105", "Electrical", "Other",
                                     "Buzzing sound near switch", false, id2, err, t0 + 10));
        assert(id2 == "CMP-1002");

        // CMP-1003: P1 Recognised safety hazard ("Severe flooding") even with explicit flag = false!
        assert(mgr.registerComplaint("STU-101", "B-204", "Plumbing", "Severe flooding",
                                     "Pipe burst in bathroom", false, id3, err, t0 + 20));
        assert(id3 == "CMP-1003");

        // CMP-1004: P4 Routine cleaning (second P4 for FIFO check)
        assert(mgr.registerComplaint("STU-102", "A-105", "Furniture", "Loose drawer handle",
                                     "Handle loose", false, id4, err, t0 + 30));
        assert(id4 == "CMP-1004");

        // CMP-1005: P1 Short circuit (later timestamp than CMP-1003 -> equal priority FCFS)
        assert(mgr.registerComplaint("STU-101", "B-204", "Electrical", "Short circuit",
                                     "Sparks in socket", false, id5, err, t0 + 40));
        assert(id5 == "CMP-1005");

        assert(mgr.totalComplaints() == 5);
        assert(mgr.pendingHeapCount() == 3);         // CMP-1002 (P3), CMP-1003 (P1), CMP-1005 (P1)
        assert(mgr.pendingRoutineQueueCount() == 2); // CMP-1001 (P4), CMP-1004 (P4)

        // Verify active safety hazard auto-detected and cannot be downgraded
        Complaint fetched;
        assert(mgr.findComplaintForWarden(id3, fetched));
        assert(fetched.isSafetyHazard() && fetched.getPriority() == "P1");
        assert(!mgr.overrideComplaintPriority("WRD-01", id3, "P2", "Try downgrade", err, t0 + 50));

        // Verify unknown issue flagged for review
        assert(mgr.findComplaintForWarden(id2, fetched));
        assert(fetched.getPriority() == "P3" && fetched.getNeedsWardenReview());

        // 4. Student ownership enforcement
        assert(!mgr.findComplaintForStudent(id2, "STU-101", fetched, err)); // STU-101 cannot view STU-102's CMP-1002
        std::vector<ComplaintEvent> stuEvents;
        assert(!mgr.getComplaintHistoryForStudent(id2, "STU-101", stuEvents, err));
        assert(mgr.findComplaintForStudent(id1, "STU-101", fetched, err));
        assert(mgr.getStudentComplaints("STU-101").size() == 3);
        assert(mgr.getStudentComplaints("STU-102").size() == 2);

        // 5. Prioritized queue order check: P1 (CMP-1003, CMP-1005) -> P3 (CMP-1002) -> P4 FIFO (CMP-1001, CMP-1004)
        std::vector<Complaint> prio = mgr.getPrioritizedPendingComplaints();
        assert(prio.size() == 5);
        assert(prio[0].getComplaintId() == "CMP-1003");
        assert(prio[1].getComplaintId() == "CMP-1005");
        assert(prio[2].getComplaintId() == "CMP-1002");
        assert(prio[3].getComplaintId() == "CMP-1001");
        assert(prio[4].getComplaintId() == "CMP-1004");

        // 6. Priority override moves CMP-1001 (P4 -> P2) from RoutineQueue to PriorityHeap
        //    and moves CMP-1002 (P3 -> P4) from PriorityHeap to RoutineQueue!
        assert(mgr.overrideComplaintPriority("WRD-01", id1, "P2", "VIP inspection today", err, t0 + 60));
        assert(mgr.overrideComplaintPriority("WRD-01", id2, "P4", "Minor harmless hum", err, t0 + 70));
        assert(mgr.pendingHeapCount() == 3);         // CMP-1003 (P1), CMP-1005 (P1), CMP-1001 (P2)
        assert(mgr.pendingRoutineQueueCount() == 2); // CMP-1002 (P4, t0+10), CMP-1004 (P4, t0+30)

        prio = mgr.getPrioritizedPendingComplaints();
        assert(prio[0].getComplaintId() == "CMP-1003"); // P1
        assert(prio[1].getComplaintId() == "CMP-1005"); // P1
        assert(prio[2].getComplaintId() == "CMP-1001"); // P2
        assert(prio[3].getComplaintId() == "CMP-1002"); // P4 (t0+10)
        assert(prio[4].getComplaintId() == "CMP-1004"); // P4 (t0+30)

        // 7. Deadline warning & escalation views (CMP-1003 is P1 submitted at t0+20: warning at +2720, deadline at +3620)
        //    At t0+2720, CMP-1005 (submitted at t0+40, warning at +2740) has not hit 75% yet.
        std::vector<Complaint> warnAt2720 = mgr.getApproachingDeadlineComplaints(t0 + 2720);
        assert(warnAt2720.size() == 1 && warnAt2720[0].getComplaintId() == "CMP-1003");
        std::vector<Complaint> escAt3620 = mgr.getEscalatedComplaints(t0 + 3620);
        assert(escAt3620.size() == 1 && escAt3620[0].getComplaintId() == "CMP-1003");

        // 8. Status transitions, UndoStack, and Rollback on simulated write failure
        assert(!mgr.updateComplaintStatus("WRD-01", id3, "Resolved", "Skip", err, t0 + 100)); // Cannot skip In Progress
        assert(mgr.updateComplaintStatus("WRD-01", id3, "In Progress", "", err, t0 + 100));
        assert(mgr.pendingHeapCount() == 2); // CMP-1003 removed from pending heap while In Progress
        assert(mgr.getInProgressComplaints().size() == 1);
        assert(mgr.undoableActionCount() == 1);

        // Undo CMP-1003 back to Pending
        assert(mgr.undoLastStatusChange("WRD-01", "Marked wrong complaint In Progress", undoneId, err, t0 + 120));
        assert(undoneId == id3);
        assert(mgr.pendingHeapCount() == 3); // Restored to heap!
        assert(mgr.undoableActionCount() == 0);

        // Mark CMP-1003 In Progress again, then Resolve it
        assert(mgr.updateComplaintStatus("WRD-01", id3, "In Progress", "", err, t0 + 150));
        assert(mgr.undoableActionCount() == 1);
        assert(mgr.updateComplaintStatus("WRD-01", id3, "Resolved", "Replaced main pipe valve", err, t0 + 500));
        assert(mgr.undoableActionCount() == 0); // Resolved cannot be undone!
        assert(!mgr.undoLastStatusChange("WRD-01", "Try reopen", undoneId, err, t0 + 600));

        // Verify resolved metrics & stopped escalation
        assert(mgr.findComplaintForWarden(id3, fetched));
        assert(fetched.getStatus() == "Resolved");
        assert(fetched.getResolutionDurationSeconds() == 480); // (t0+500) - (t0+20)
        assert(!fetched.wasDeadlineMissed());
        assert(!fetched.isEscalated(t0 + 10000));

        // Mark CMP-1005 In Progress (so an eligible undo survives application restart!)
        assert(mgr.updateComplaintStatus("WRD-01", id5, "In Progress", "", err, t0 + 550));
        assert(mgr.undoableActionCount() == 1);

        // Simulated write failure rolls back in-memory state cleanly
        mgr.setSimulateWriteFailure(true);
        assert(!mgr.updateComplaintStatus("WRD-01", id5, "Resolved", "Should fail write", err, t0 + 700));
        assert(mgr.findComplaintForWarden(id5, fetched) && fetched.getStatus() == "In Progress");
        mgr.setSimulateWriteFailure(false);

        // Filtering checks
        assert(mgr.filterComplaints("Electrical", "", "", "", t0 + 600).size() == 2);
        assert(mgr.filterComplaints("", "P1", "Resolved", "", t0 + 600).size() == 1);
    }

    // 9. Application Restart & Persistence Verification
    {
        ComplaintManager restarted(testDir);
        assert(restarted.initialize(err));
        assert(restarted.totalComplaints() == 5);
        assert(restarted.pendingHeapCount() == 1);         // CMP-1001 (P2)
        assert(restarted.pendingRoutineQueueCount() == 2); // CMP-1002 (P4), CMP-1004 (P4)
        assert(restarted.getInProgressComplaints().size() == 1); // CMP-1005
        assert(restarted.undoableActionCount() == 1);      // Reconstructed from complaint_history.csv!

        // Undo CMP-1005 after restart!
        std::string undoneId;
        assert(restarted.undoLastStatusChange("WRD-01", "Undo after restart", undoneId, err, t0 + 800));
        assert(undoneId == "CMP-1005");
        assert(restarted.pendingHeapCount() == 2); // CMP-1005 restored to PriorityHeap!

        // Next generated complaint ID after restart must be CMP-1006 (no duplicates)
        std::string id6;
        assert(restarted.registerComplaint("STU-101", "B-204", "Cleaning", "Hazardous waste",
                                           "Broken chemical bottle", false, id6, err, t0 + 900));
        assert(id6 == "CMP-1006");

        // Verify history and priority override reason preserved across restarts
        Complaint reloaded1;
        assert(restarted.findComplaintForWarden("CMP-1001", reloaded1));
        assert(reloaded1.getPriority() == "P2");
        assert(reloaded1.getPriorityChangeReason() == "VIP inspection today");

        std::vector<ComplaintEvent> hist5 = restarted.getComplaintHistory("CMP-1005");
        assert(hist5.size() == 4); // CREATED, PRIORITY_ASSIGNED, STATUS_CHANGE, STATUS_UNDO
        assert(hist5.back().eventType == "STATUS_UNDO");

        // 10. Regression: Priority override + undo conflict across restart
        std::string id7, id8;
        assert(restarted.registerComplaint("STU-101", "B-204", "Electrical", "Faulty tubelight",
                                           "Flickering tube", false, id7, err, t0 + 910));
        assert(restarted.registerComplaint("STU-102", "A-105", "Plumbing", "Leaking tap",
                                           "Tap dripping", false, id8, err, t0 + 920));
        assert(restarted.updateComplaintStatus("WRD-01", id7, "In Progress", "", err, t0 + 930));
        assert(restarted.updateComplaintStatus("WRD-01", id8, "In Progress", "", err, t0 + 940));
        // Conflicting priority override on CMP-1008 while In Progress invalidates its undo
        assert(restarted.overrideComplaintPriority("WRD-01", id8, "P2", "Leak worsened", err, t0 + 950));
    }

    // Restart again: CMP-1007 must still be undoable, while CMP-1008 undo was invalidated
    {
        ComplaintManager restarted2(testDir);
        assert(restarted2.initialize(err));
        assert(restarted2.undoableActionCount() == 1);
        std::string undoneId;
        assert(restarted2.undoLastStatusChange("WRD-01", "Verify surviving undo entry", undoneId, err, t0 + 960));
        assert(undoneId == "CMP-1007");
        assert(restarted2.undoableActionCount() == 0);
        Complaint c8;
        assert(restarted2.findComplaintForWarden("CMP-1008", c8));
        assert(c8.getStatus() == "In Progress" && c8.getPriority() == "P2");
    }

    fs::remove_all(testDir, ec);

    // 11. Regression: End-to-end FCFS ordering across CMP-9999 and CMP-10000 with identical timestamps
    const std::string bigIdDir = "backend/tests/tmp_manager_9999_data";
    assert(bigIdDir != "data" && bigIdDir.find("tmp_") != std::string::npos);
    fs::remove_all(bigIdDir, ec);
    fs::create_directories(bigIdDir, ec);
    {
        std::ofstream sOut(bigIdDir + "/settings.csv", std::ios::binary);
        assert(sOut.is_open());
        sOut << "key,value\nnextComplaintNum,9999\nnextEventNum,9999\n";
    }
    {
        ComplaintManager bigMgr(bigIdDir);
        assert(bigMgr.initialize(err));
        std::string a, b, c, d;
        assert(bigMgr.registerComplaint("STU-101", "B-204", "Electrical", "Faulty tubelight", "Light 1", false, a, err, t0));
        assert(bigMgr.registerComplaint("STU-102", "A-105", "Electrical", "Faulty tubelight", "Light 2", false, b, err, t0));
        assert(bigMgr.registerComplaint("STU-101", "B-204", "Cleaning", "Routine room cleaning", "Clean 1", false, c, err, t0));
        assert(bigMgr.registerComplaint("STU-102", "A-105", "Cleaning", "Routine room cleaning", "Clean 2", false, d, err, t0));
        assert(a == "CMP-9999" && b == "CMP-10000" && c == "CMP-10001" && d == "CMP-10002");

        std::vector<Complaint> ordered = bigMgr.getPrioritizedPendingComplaints();
        assert(ordered.size() == 4);
        assert(ordered[0].getComplaintId() == "CMP-9999");
        assert(ordered[1].getComplaintId() == "CMP-10000");
        assert(ordered[2].getComplaintId() == "CMP-10001");
        assert(ordered[3].getComplaintId() == "CMP-10002");
    }
    fs::remove_all(bigIdDir, ec);

    std::cout << "ALL_COMPLAINT_MANAGER_TESTS_PASSED\n";
    return 0;
}
