#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "managers/RoomManager.h"
#include "managers/ComplaintManager.h"

namespace fs = std::filesystem;

static std::string readRawFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open());
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static void writeRawFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
}

int main() {
    const std::string testDir = "backend/tests/tmp_room_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    const std::time_t t0 = 1765800000;
    std::string err;

    // 1. Clean startup & basic block/room creation (1-, 2-, 3-, 6-bed rooms; no pre-seeded data)
    {
        RoomManager mgr(testDir);
        assert(mgr.initialize(err));
        assert(mgr.totalBlocks() == 0 && mgr.totalRooms() == 0);
        assert(mgr.totalAllocations() == 0 && mgr.totalTransfers() == 0);

        // Register a 4th demo student for multi-student capacity tests
        mgr.registerKnownStudent("STU-104");

        // Non-existent warden / student role trying warden actions must be rejected
        std::string blkA, blkB, blkInactive, rmA101, rmB101, rmB202, rmB203, rmInact;
        assert(!mgr.createBlock("WRD-999", "Block A", blkA, err));
        assert(!mgr.createBlock("STU-101", "Block A", blkA, err));

        assert(mgr.createBlock("WRD-01", "Block A", blkA, err) && blkA == "BLK-101");
        assert(mgr.createBlock("WRD-01", "Block B", blkB, err) && blkB == "BLK-102");
        assert(mgr.createBlock("WRD-01", "Block C", blkInactive, err) && blkInactive == "BLK-103");
        // Duplicate block name rejected (case-insensitive)
        std::string dupBlk;
        assert(!mgr.createBlock("WRD-01", "block a", dupBlk, err));

        // Create 1-, 2-, 3-, and 6-bed rooms; same room number allowed across different blocks
        assert(mgr.createRoom("WRD-01", blkA, "101", 1, rmA101, err) && rmA101 == "RM-1001");
        assert(mgr.createRoom("WRD-01", blkB, "101", 2, rmB101, err) && rmB101 == "RM-1002");
        assert(mgr.createRoom("WRD-01", blkB, "202", 3, rmB202, err) && rmB202 == "RM-1003");
        assert(mgr.createRoom("WRD-01", blkB, "203", 6, rmB203, err) && rmB203 == "RM-1004");
        assert(mgr.createRoom("WRD-01", blkInactive, "301", 2, rmInact, err) && rmInact == "RM-1005");

        // Duplicate room in same block & out-of-range capacities (<1 or >6) rejected
        std::string dupRm;
        assert(!mgr.createRoom("WRD-01", blkA, "101", 2, dupRm, err));
        assert(!mgr.createRoom("WRD-01", blkA, "102", 0, dupRm, err));
        assert(!mgr.createRoom("WRD-01", blkA, "102", -2, dupRm, err));
        assert(!mgr.createRoom("WRD-01", blkA, "102", 7, dupRm, err));
        assert(!mgr.createRoom("WRD-01", blkA, "102", 25, dupRm, err));
        assert(!mgr.createRoom("WRD-01", "BLK-999", "102", 2, dupRm, err));

        // Deactivate Block C and confirm allocation / new room creation in inactive block is blocked
        assert(mgr.setBlockActive("WRD-01", blkInactive, false, err));
        assert(!mgr.createRoom("WRD-01", blkInactive, "302", 2, dupRm, err));
        std::string badAlloc;
        assert(!mgr.allocateStudent("WRD-01", "STU-101", rmInact, badAlloc, err, t0));

        // 2. Student room allocation, duplicate prevention, full room prevention, invalid IDs/timestamps
        assert(!mgr.allocateStudent("WRD-01", "STU-999", rmA101, badAlloc, err, t0)); // Non-existent student
        assert(!mgr.allocateStudent("WRD-01", "WRD-01", rmA101, badAlloc, err, t0));  // Warden cannot be allocated
        assert(!mgr.allocateStudent("WRD-01", "STU-101", "RM-9999", badAlloc, err, t0));
        assert(!mgr.allocateStudent("WRD-01", "STU-101", rmA101, badAlloc, err, 0));  // Invalid timestamp

        std::string alloc1, alloc2, alloc3;
        assert(mgr.allocateStudent("WRD-01", "STU-101", rmA101, alloc1, err, t0)); // RM-1001 (cap 1 -> full)
        assert(!mgr.allocateStudent("WRD-01", "STU-101", rmB101, badAlloc, err, t0 + 10)); // Duplicate student alloc
        assert(!mgr.allocateStudent("WRD-01", "STU-102", rmA101, badAlloc, err, t0 + 10)); // Room full!

        // Cannot reduce capacity below occupancy, set out-of-range (>6 or <=0), or deactivate occupied room
        assert(!mgr.updateRoomCapacity("WRD-01", rmA101, 0, err));
        assert(!mgr.updateRoomCapacity("WRD-01", rmA101, 7, err));
        assert(!mgr.updateRoomCapacity("WRD-01", rmA101, 25, err));
        assert(mgr.allocateStudent("WRD-01", "STU-102", rmB101, alloc2, err, t0 + 20)); // RM-1002: 1/2
        assert(mgr.allocateStudent("WRD-01", "STU-104", rmB101, alloc3, err, t0 + 30)); // RM-1002: 2/2 (full)
        assert(!mgr.updateRoomCapacity("WRD-01", rmB101, 1, err)); // Occupancy is 2!
        assert(mgr.updateRoomCapacity("WRD-01", rmB101, 3, err));  // Increasing capacity works (2/3)
        assert(!mgr.setRoomActive("WRD-01", rmB101, false, err));  // Occupied room cannot be deactivated
        assert(!mgr.setBlockActive("WRD-01", blkB, false, err));   // Block with occupants cannot be deactivated

        // 3. Privacy & unauthorized ownership checks
        std::vector<RoomAvailabilityView> availViews = mgr.getPublicRooms(true);
        // RoomAvailabilityView exposes capacity/availability only (no occupant IDs)
        bool sawRmA101 = false;
        for (const auto& v : availViews) {
            if (v.roomId == rmA101) sawRmA101 = true; // RM-1001 is full (0 available), so excluded!
        }
        assert(!sawRmA101);

        RoomAllocation stuAlloc;
        std::vector<RoomAllocation> stuHist;
        std::vector<RoomTransferRequest> stuTrfs;
        assert(!mgr.getStudentActiveAllocation("STU-102", "STU-101", stuAlloc, err));
        assert(!mgr.getStudentAllocationHistory("STU-102", "STU-101", stuHist, err));
        assert(!mgr.getStudentTransferHistory("STU-102", "STU-101", stuTrfs, err));
        assert(mgr.getStudentAllocationHistory("STU-101", "STU-101", stuHist, err) && stuHist.size() == 1);

        // 4. Transfer requests: validation, competing final bed, rejection (mandatory note), approval (optional note)
        std::string trfBad;
        assert(!mgr.requestTransfer("STU-103", rmB202, "Want room", trfBad, err, t0 + 40)); // STU-103 unallocated
        assert(!mgr.requestTransfer("STU-101", rmA101, "Same room", trfBad, err, t0 + 40)); // Same room
        assert(!mgr.requestTransfer("STU-101", rmInact, "Inactive block", trfBad, err, t0 + 40));
        assert(!mgr.requestTransfer("STU-101", rmB202, "   ", trfBad, err, t0 + 40)); // Blank reason
        assert(!mgr.requestTransfer("STU-101", rmB202, "Too early", trfBad, err, t0 - 1)); // Timestamp < startAt

        // Lower RM-1002 back to cap 2? No, occupancy is 2, so capacity=2 has 0 free;
        // Let's reduce RM-1002 capacity to 2? It has 2/2? Wait: earlier we set it to 3 (2/3, 1 bed left!).
        // Both STU-101 and STU-103? Allocate STU-103 to RM-1003 first so STU-101 & STU-103 compete for RM-1002's final bed!
        std::string alloc4;
        assert(mgr.allocateStudent("WRD-01", "STU-103", rmB202, alloc4, err, t0 + 40));

        std::string trf1, trf2;
        assert(mgr.requestTransfer("STU-101", rmB101, "Closer to friend", trf1, err, t0 + 50));
        assert(!mgr.requestTransfer("STU-101", rmB203, "Duplicate pending", trfBad, err, t0 + 55));
        assert(mgr.requestTransfer("STU-103", rmB101, "Need ground floor", trf2, err, t0 + 60));

        // FIFO pending check
        std::vector<RoomTransferRequest> pending = mgr.getPendingTransfersFifo();
        assert(pending.size() == 2 && pending[0].getTransferId() == trf1 && pending[1].getTransferId() == trf2);

        // Rejection requires non-blank note; invalid timestamp rejected
        assert(!mgr.decideTransfer("WRD-01", trf1, false, "   ", err, t0 + 70));
        assert(!mgr.decideTransfer("WRD-01", trf1, true, "", err, t0 + 45)); // Earlier than createdAt (t0 + 50)

        // Approve trf1 (optional blank decision note allowed!) -> RM-1001 goes 1->0, RM-1002 goes 2->3 (full!)
        assert(mgr.decideTransfer("WRD-01", trf1, true, "", err, t0 + 80));
        Room r1, r2;
        assert(mgr.findRoomForWarden(rmA101, r1) && r1.getOccupiedCount() == 0);
        assert(mgr.findRoomForWarden(rmB101, r2) && r2.getOccupiedCount() == 3 && r2.isFull());

        // Second competing request (trf2 for final bed in RM-1002) MUST fail approval now!
        assert(!mgr.decideTransfer("WRD-01", trf2, true, "Attempt overbook", err, t0 + 90));
        // Reject trf2 cleanly with mandatory note
        assert(mgr.decideTransfer("WRD-01", trf2, false, "Destination room is full", err, t0 + 95));

        // 5. Vacating a student while a transfer request is pending auto-closes the pending transfer
        std::string trf3;
        assert(mgr.requestTransfer("STU-103", rmA101, "Quiet single room", trf3, err, t0 + 100));
        assert(!mgr.removeStudentFromRoom("WRD-01", "STU-103", err, t0 + 90)); // Earlier than trf3 createdAt!
        assert(mgr.removeStudentFromRoom("WRD-01", "STU-103", err, t0 + 110));
        assert(!mgr.hasActiveAllocation("STU-103"));
        // Verify trf3 is no longer Pending (auto-rejected) and STU-103 can be reallocated & request again!
        assert(mgr.getPendingTransfersFifo().empty());
        assert(mgr.getStudentTransferHistory("STU-103", "STU-103", stuTrfs, err));
        assert(stuTrfs.back().getTransferId() == trf3 && stuTrfs.back().getStatus() == "Rejected");

        std::string alloc5, trf4;
        assert(mgr.allocateStudent("WRD-01", "STU-103", rmB203, alloc5, err, t0 + 120));
        assert(mgr.requestTransfer("STU-103", rmA101, "Try single room again", trf4, err, t0 + 130));
        assert(mgr.decideTransfer("WRD-01", trf4, true, "Approved after vacate", err, t0 + 140));
    }

    // 6. Restart & Room Occupancy Reconstruction + ID Uniqueness + ComplaintManager Coexistence
    {
        ComplaintManager cmpMgr(testDir);
        assert(cmpMgr.initialize(err));

        RoomManager restarted(testDir);
        restarted.registerKnownStudent("STU-104");
        assert(restarted.initialize(err));

        // Verify reconstructed room occupancies after restart
        Room rA101, rB101, rB202, rB203;
        assert(restarted.findRoomForWarden("RM-1001", rA101) && rA101.getOccupiedCount() == 1 && rA101.hasOccupant("STU-103"));
        assert(restarted.findRoomForWarden("RM-1002", rB101) && rB101.getOccupiedCount() == 3);
        assert(restarted.findRoomForWarden("RM-1003", rB202) && rB202.getOccupiedCount() == 0);
        assert(restarted.findRoomForWarden("RM-1004", rB203) && rB203.getOccupiedCount() == 0);

        // Register a complaint using STU-101's live room snapshot, then verify Complaint + Room IDs stay unique
        std::string roomDisp, rId, cmpId;
        assert(restarted.getStudentActiveRoomDisplay("STU-101", roomDisp, rId));
        assert(roomDisp == "Block B - 101");
        assert(cmpMgr.registerComplaint("STU-101", roomDisp, "Electrical", "Faulty tubelight",
                                        "Light flickering", cmpId, err, t0 + 200));
        assert(cmpId == "CMP-1001");

        // Creating a new block/room after restart gets BLK-104 / RM-1006 (no ID collision)
        std::string blkD, rmD;
        assert(restarted.createBlock("WRD-01", "Block D", blkD, err) && blkD == "BLK-104");
        assert(restarted.createRoom("WRD-01", blkD, "101", 4, rmD, err) && rmD == "RM-1006");

        // 7. Interrupted Room transaction blocks cross-repo settings writes until recovered,
        //    and Room recovery preserves existing Complaint counters in settings.csv!
        restarted.setSimulateMidCommitCrash(true);
        std::string failedRm;
        assert(!restarted.createRoom("WRD-01", blkD, "102", 4, failedRm, err));
        restarted.setSimulateMidCommitCrash(false);
        assert(fs::exists(testDir + "/.room_commit_journal"));

        // Day 5 storage safety: ComplaintManager must refuse to modify shared settings.csv
        // while .room_commit_journal remains unresolved!
        std::string blockedCmpId;
        assert(!cmpMgr.registerComplaint("STU-102", roomDisp, "Cleaning", "Routine room cleaning",
                                         "Dusty floor", blockedCmpId, err, t0 + 205));
        assert(err.find("unresolved") != std::string::npos);

        // Now RoomManager restarts and recovers .room_commit_journal:
        // RM-1007 must be rolled back, AND nextComplaintNum=1002 in settings.csv MUST be preserved!
        RoomManager recovered(testDir);
        recovered.registerKnownStudent("STU-104");
        assert(recovered.initialize(err));
        assert(!fs::exists(testDir + "/.room_commit_journal"));
        Room nonExistent;
        assert(!recovered.findRoomForWarden("RM-1007", nonExistent));

        std::string settingsContent = readRawFile(testDir + "/settings.csv");
        assert(settingsContent.find("nextComplaintNum,1002") != std::string::npos);

        // Once recovered, ComplaintManager succeeds cleanly and gets CMP-1002
        std::string cmpId2;
        assert(cmpMgr.registerComplaint("STU-102", roomDisp, "Cleaning", "Routine room cleaning",
                                        "Dusty floor", cmpId2, err, t0 + 210));
        assert(cmpId2 == "CMP-1002");

        // Next complaint ID after restart is CMP-1003
        ComplaintManager cmpRestarted(testDir);
        assert(cmpRestarted.initialize(err));
        std::string cmpId3;
        assert(cmpRestarted.registerComplaint("STU-103", "Block A - 101", "Furniture", "Broken study table",
                                            "Leg cracked", cmpId3, err, t0 + 220));
        assert(cmpId3 == "CMP-1003");
    }

    // 8. Missing or malformed CSV files rejected without silent overwrite
    {
        std::string savedAllocs = readRawFile(testDir + "/room_allocations.csv");
        fs::remove(testDir + "/room_allocations.csv", ec);
        RoomManager missingAllocMgr(testDir);
        assert(!missingAllocMgr.initialize(err));
        assert(!fs::exists(testDir + "/room_allocations.csv")); // Not silently recreated!
        writeRawFile(testDir + "/room_allocations.csv", savedAllocs);

        // Empty 0-byte rooms.csv rejected without overwrite
        std::string savedRooms = readRawFile(testDir + "/rooms.csv");
        writeRawFile(testDir + "/rooms.csv", "");
        RoomManager emptyRoomsMgr(testDir);
        assert(!emptyRoomsMgr.initialize(err));
        assert(readRawFile(testDir + "/rooms.csv").empty());
        writeRawFile(testDir + "/rooms.csv", savedRooms);

        // 8b. Regression: CSV loading rejects active allocation in an inactive room
        //     and active allocation in an active room inside an inactive hostel block
        std::string savedBlocks = readRawFile(testDir + "/hostel_blocks.csv");
        // RM-1003 (BLK-102, 202, cap 3, active) is currently empty -> add active alloc in CSV for STU-104,
        // then mark RM-1003 inactive in rooms.csv and confirm initialize() fails
        std::string allocsWithInactiveRoom = savedAllocs +
            "ALLOC-9001,STU-104,RM-1003,2026-12-15T10:00:00Z,\n";
        std::string roomsWithInactiveRm1003 = savedRooms;
        std::size_t posRm1003 = roomsWithInactiveRm1003.find("RM-1003,BLK-102,202,3,1");
        assert(posRm1003 != std::string::npos);
        roomsWithInactiveRm1003.replace(posRm1003, std::string("RM-1003,BLK-102,202,3,1").size(),
                                        "RM-1003,BLK-102,202,3,0");
        writeRawFile(testDir + "/room_allocations.csv", allocsWithInactiveRoom);
        writeRawFile(testDir + "/rooms.csv", roomsWithInactiveRm1003);
        RoomManager inactiveRoomLoadMgr(testDir);
        assert(!inactiveRoomLoadMgr.initialize(err));

        // Now mark RM-1005 (which belongs to inactive block BLK-103) as active in rooms.csv,
        // point active alloc to RM-1005 while BLK-103 remains inactive, and confirm initialize() fails
        std::string roomsWithActiveRmInInactiveBlk = savedRooms;
        std::size_t posRm1005 = roomsWithActiveRmInInactiveBlk.find("RM-1005,BLK-103,301,2,1");
        assert(posRm1005 != std::string::npos);
        std::string allocsInInactiveBlock = savedAllocs +
            "ALLOC-9002,STU-104,RM-1005,2026-12-15T10:00:00Z,\n";
        writeRawFile(testDir + "/rooms.csv", roomsWithActiveRmInInactiveBlk);
        writeRawFile(testDir + "/room_allocations.csv", allocsInInactiveBlock);
        RoomManager inactiveBlockLoadMgr(testDir);
        assert(!inactiveBlockLoadMgr.initialize(err));

        // Restore valid state
        writeRawFile(testDir + "/rooms.csv", savedRooms);
        writeRawFile(testDir + "/room_allocations.csv", savedAllocs);
        writeRawFile(testDir + "/hostel_blocks.csv", savedBlocks);
    }

    fs::remove_all(testDir, ec);

    // 9. Verify all files in samples/ are valid and mutually consistent
    {
        const std::string samplesTestDir = "backend/tests/tmp_samples_verify";
        assert(samplesTestDir != "data" && samplesTestDir.find("tmp_") != std::string::npos);
        fs::remove_all(samplesTestDir, ec);
        fs::create_directories(samplesTestDir, ec);

        const std::vector<std::string> sampleFiles = {
            "complaints.csv", "complaint_history.csv",
            "hostel_blocks.csv", "rooms.csv",
            "room_allocations.csv", "room_transfers.csv"
        };
        for (const std::string& f : sampleFiles) {
            fs::copy_file("samples/" + f, samplesTestDir + "/" + f,
                          fs::copy_options::overwrite_existing, ec);
            assert(!ec);
        }

        ComplaintManager sampleCmpMgr(samplesTestDir);
        assert(sampleCmpMgr.initialize(err));
        assert(sampleCmpMgr.totalComplaints() == 3);

        RoomManager sampleRoomMgr(samplesTestDir);
        assert(sampleRoomMgr.initialize(err));
        assert(sampleRoomMgr.totalBlocks() == 2);
        assert(sampleRoomMgr.totalRooms() == 3);
        assert(sampleRoomMgr.totalAllocations() == 2);
        assert(sampleRoomMgr.totalTransfers() == 1);
        assert(sampleRoomMgr.getPendingTransfersFifo().size() == 1);

        fs::remove_all(samplesTestDir, ec);
    }

    std::cout << "ALL_ROOM_MANAGEMENT_TESTS_PASSED\n";
    return 0;
}
