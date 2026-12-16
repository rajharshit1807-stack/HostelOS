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
#include "storage/CsvUtils.h"

namespace fs = std::filesystem;

static std::string readRaw(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open());
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main() {
    const std::string testDir = "backend/tests/tmp_mess_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::string err;

    // 2026-12-15 06:00 IST = 2026-12-15T00:30:00Z
    std::time_t tInit = 0;
    assert(CsvUtils::parseIsoUtc("2026-12-15T00:30:00Z", tInit));

    // 1. Refuse MessManager init if RoomManager or LeaveManager is uninitialized (no silent fabrication)
    {
        RoomManager uninitRooms(testDir);
        LeaveManager uninitLeaves(testDir);
        MessManager messMgr(testDir);
        assert(!messMgr.initialize(uninitRooms, uninitLeaves, err, tInit));
    }

    // 2. Clean defaults, deadlines, Asia/Kolkata (UTC+05:30), opt-out & exact cutoff checks
    {
        ComplaintManager cmpMgr(testDir);
        RoomManager roomMgr(testDir);
        LeaveManager leaveMgr(testDir);
        MessManager messMgr(testDir);

        assert(cmpMgr.initialize(err));
        assert(roomMgr.initialize(err));
        assert(leaveMgr.initialize(err));
        assert(messMgr.initialize(roomMgr, leaveMgr, err, tInit));

        assert(messMgr.getWeeklyMenu().size() == 21);
        assert(messMgr.getAllDeadlines().size() == 3);
        assert(messMgr.getTzOffsetMinutes() == 330);
        assert(messMgr.getFinalizedCounts().empty());

        MessMenuEntry monB;
        assert(messMgr.getMenuEntry("Monday", "Breakfast", monB));
        assert(monB.isEnabled() && monB.getMenuText() == "Menu not configured");

        // Allocate 3 students at tInit so eligibleResidents == 3
        std::string blkId, rmId, a1, a2, a3;
        assert(roomMgr.createBlock("WRD-01", "Block A", blkId, err));
        assert(roomMgr.createRoom("WRD-01", blkId, "101", 4, rmId, err));
        assert(roomMgr.allocateStudent("WRD-01", "STU-101", rmId, a1, err, tInit));
        assert(roomMgr.allocateStudent("WRD-01", "STU-102", rmId, a2, err, tInit));
        assert(roomMgr.allocateStudent("WRD-01", "STU-103", rmId, a3, err, tInit));

        // 2026-12-16 Lunch cutoff: 09:00 IST = 2026-12-16T03:30:00Z; service: 12:30 IST = 07:00:00Z
        std::time_t lunchCutoff = 0, lunchService = 0;
        assert(messMgr.computeCutoffAndServiceUtc("2026-12-16", "Lunch", lunchCutoff, lunchService, err));
        std::time_t expectedLunchCut = 0, expectedLunchSvc = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-16T03:30:00Z", expectedLunchCut));
        assert(CsvUtils::parseIsoUtc("2026-12-16T07:00:00Z", expectedLunchSvc));
        assert(lunchCutoff == expectedLunchCut && lunchService == expectedLunchSvc);

        // 2026-12-16 Breakfast cutoff: prev day 22:00 IST = 2026-12-15T16:30:00Z; service: 07:30 IST = 02:00:00Z
        std::time_t bfastCutoff = 0, bfastService = 0;
        assert(messMgr.computeCutoffAndServiceUtc("2026-12-16", "Breakfast", bfastCutoff, bfastService, err));
        std::time_t expectedBfastCut = 0, expectedBfastSvc = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-15T16:30:00Z", expectedBfastCut));
        assert(CsvUtils::parseIsoUtc("2026-12-16T02:00:00Z", expectedBfastSvc));
        assert(bfastCutoff == expectedBfastCut && bfastService == expectedBfastSvc);

        // 2026-12-16 Dinner cutoff: 16:00 IST = 2026-12-16T10:30:00Z; service: 19:30 IST = 14:00:00Z
        std::time_t dinnerCutoff = 0, dinnerService = 0;
        assert(messMgr.computeCutoffAndServiceUtc("2026-12-16", "Dinner", dinnerCutoff, dinnerService, err));

        // STU-101 opts out before Lunch cutoff -> duplicate rejected -> invalid date/meal rejected
        assert(messMgr.optOutMeal("STU-101", "2026-12-16", "Lunch", err, lunchCutoff - 60));
        assert(!messMgr.optOutMeal("STU-101", "2026-12-16", "Lunch", err, lunchCutoff - 30));
        assert(!messMgr.optOutMeal("STU-101", "2026-13-45", "Lunch", err, lunchCutoff - 30));
        assert(!messMgr.optOutMeal("STU-101", "2026-12-16", "Brunch", err, lunchCutoff - 30));
        assert(!messMgr.optOutMeal("STU-999", "2026-12-16", "Lunch", err, lunchCutoff - 30));

        // Exact deadline boundary checks (at cutoff == rejected, after cutoff == rejected)
        assert(!messMgr.optOutMeal("STU-102", "2026-12-16", "Lunch", err, lunchCutoff));
        assert(!messMgr.optOutMeal("STU-102", "2026-12-16", "Lunch", err, lunchCutoff + 1));

        // Privacy checks
        std::vector<MealPreference> prefs;
        bool optedOut = false;
        assert(!messMgr.getStudentPreferences("STU-102", "STU-101", prefs, err));
        assert(!messMgr.hasStudentOptedOut("STU-102", "STU-101", "2026-12-16", "Lunch", optedOut, err));
        assert(messMgr.hasStudentOptedOut("STU-101", "STU-101", "2026-12-16", "Lunch", optedOut, err) && optedOut);

        // Cancel & re-opt-out before cutoff works; cancel after cutoff rejected
        assert(messMgr.optOutMeal("STU-102", "2026-12-16", "Dinner", err, dinnerCutoff - 300));
        assert(messMgr.cancelOptOut("STU-102", "2026-12-16", "Dinner", err, dinnerCutoff - 200));
        assert(!messMgr.cancelOptOut("STU-101", "2026-12-16", "Lunch", err, lunchCutoff + 5));

        // 3. Partial-day leave boundary + no double-counting check!
        // Submit & approve leave for STU-101 covering [lunchService, dinnerService):
        // Covers Lunch (departureAt == lunchService), does NOT cover Dinner (returnAt == dinnerService)!
        std::string lv1;
        assert(leaveMgr.submitLeave("STU-101", lunchService, dinnerService, "Medical appt", lv1, err, tInit + 600));
        assert(leaveMgr.decideLeave("WRD-01", lv1, true, "OK", err, lunchCutoff - 120));

        // Note: STU-101 ALSO has manual opt-out on 2026-12-16 Lunch -> must subtract ONLY ONCE!
        MealDemandSummary lunchPreview;
        assert(messMgr.getMealDemandSummary("2026-12-16", "Lunch", roomMgr, leaveMgr, lunchPreview, err, lunchCutoff - 60));
        assert(lunchPreview.eligibleResidents == 3);
        assert(lunchPreview.manualOptOuts == 1);
        assert(lunchPreview.leaveExclusions == 1);
        assert(lunchPreview.bothExcluded == 1);
        assert(lunchPreview.totalExcluded == 1);
        assert(lunchPreview.expectedCount == 2); // 3 - 1 = 2 (no double-counting!)

        // Dinner at exact returnAt boundary: STU-101 is NOT covered by [lunchService, dinnerService)
        MealDemandSummary dinnerPreview;
        assert(messMgr.getMealDemandSummary("2026-12-16", "Dinner", roomMgr, leaveMgr, dinnerPreview, err, dinnerCutoff - 60));
        assert(dinnerPreview.leaveExclusions == 0);
        assert(dinnerPreview.expectedCount == 3);

        // Leave approved AFTER cutoff (for 2026-12-16 Breakfast: decided after bfastCutoff) must NOT apply!
        std::string lvLate;
        std::time_t lateDep = bfastService - 600, lateRet = bfastService + 600;
        assert(leaveMgr.submitLeave("STU-103", lateDep, lateRet, "Late approval", lvLate, err, bfastCutoff - 300));
        assert(leaveMgr.decideLeave("WRD-01", lvLate, true, "Approved late", err, bfastCutoff + 10));

        // Exact cutoff boundary consistency: leave approved AT exact 2026-12-17 Lunch cutoff
        // must NOT exclude 2026-12-17 Lunch (not approved strictly before cutoff),
        // while it DOES exclude 2026-12-18 Lunch (approved before 2026-12-18 cutoff)!
        std::time_t dec17LunchCut = 0, dec17LunchSvc = 0, dec18LunchSvc = 0;
        assert(messMgr.computeCutoffAndServiceUtc("2026-12-17", "Lunch", dec17LunchCut, dec17LunchSvc, err));
        std::time_t dec18LunchCut = 0;
        assert(messMgr.computeCutoffAndServiceUtc("2026-12-18", "Lunch", dec18LunchCut, dec18LunchSvc, err));
        std::string lvExactCut;
        assert(leaveMgr.submitLeave("STU-102", dec17LunchSvc - 600, dec18LunchSvc + 600,
                                    "Exact cutoff boundary leave", lvExactCut, err, lunchCutoff));
        assert(leaveMgr.decideLeave("WRD-01", lvExactCut, true, "At cutoff", err, dec17LunchCut));

        // 4. Disable Thursday Dinner BEFORE its cutoff passes, then test multi-day finalization + mutations
        assert(messMgr.updateMenuEntry("WRD-01", "Thursday", "Dinner", "Closed for maintenance", false,
                                       roomMgr, leaveMgr, err, tInit + 100));

        // Advance time across MULTIPLE days through 2026-12-18 15:00 IST (= 2026-12-18T09:30:00Z):
        std::time_t tDay4 = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-18T09:30:00Z", tDay4));
        assert(messMgr.finalizeDueMealCounts(tDay4, roomMgr, leaveMgr, err));

        // Check finalized counts:
        // - 2026-12-15 Lunch (09:00 IST = 03:30Z > tInit), Dinner (16:00 IST = 10:30Z): enabled meals with NO opt-outs -> finalCount == 3!
        // - 2026-12-16 Breakfast: lvLate approved AFTER bfastCutoff -> finalCount == 3!
        // - 2026-12-16 Lunch: STU-101 both manual + leave -> finalCount == 2!
        // - 2026-12-17 Lunch: lvExactCut approved AT exact cutoff -> NOT before cutoff -> finalCount == 3!
        // - 2026-12-17 Dinner (Thursday): disabled -> NOT in finalizedCounts!
        // - 2026-12-18 Lunch: lvExactCut decided before 2026-12-18 cutoff -> finalCount == 2!
        // - Dates before tInit (2026-12-14 etc.) -> NOT fabricated!
        std::vector<MealCountRecord> allFinal = messMgr.getFinalizedCounts();
        assert(!allFinal.empty());
        bool foundDec15Lunch = false, foundDec16Bfast = false, foundDec16Lunch = false;
        bool foundDec17Lunch = false, foundDec17Dinner = false, foundDec18Lunch = false, foundPreInit = false;
        for (const auto& rec : allFinal) {
            if (rec.getMealDate() < "2026-12-15") foundPreInit = true;
            if (rec.getMealDate() == "2026-12-15" && rec.getMeal() == "Lunch") {
                foundDec15Lunch = true;
                assert(rec.getFinalCount() == 3);
            }
            if (rec.getMealDate() == "2026-12-16" && rec.getMeal() == "Breakfast") {
                foundDec16Bfast = true;
                assert(rec.getFinalCount() == 3); // Late approval excluded!
            }
            if (rec.getMealDate() == "2026-12-16" && rec.getMeal() == "Lunch") {
                foundDec16Lunch = true;
                assert(rec.getFinalCount() == 2); // Overlap counted once!
            }
            if (rec.getMealDate() == "2026-12-17" && rec.getMeal() == "Lunch") {
                foundDec17Lunch = true;
                assert(rec.getFinalCount() == 3); // Decided at exact cutoff == not before cutoff!
            }
            if (rec.getMealDate() == "2026-12-17" && rec.getMeal() == "Dinner") {
                foundDec17Dinner = true;
            }
            if (rec.getMealDate() == "2026-12-18" && rec.getMeal() == "Lunch") {
                foundDec18Lunch = true;
                assert(rec.getFinalCount() == 2); // Decided before Dec 18 cutoff!
            }
        }
        assert(!foundPreInit && foundDec15Lunch && foundDec16Bfast && foundDec16Lunch &&
               foundDec17Lunch && !foundDec17Dinner && foundDec18Lunch);

        // 5. Historical immutability + deadline bounds:
        //    - Reject dayOffset outside {-1, 0}
        //    - Reject moving cutoff into the past for an unfinalized upcoming meal
        //    - Reject timestamps older than finalizedAt
        //    - Valid changes keep old finalized counts unchanged and never duplicate
        assert(!MealDeadline("Breakfast", "22:00", -2, "07:30").isValid());
        assert(!MealDeadline("Lunch", "09:00", 1, "12:30").isValid());
        assert(!messMgr.updateMealDeadline("WRD-01", "Breakfast", "22:00", -2, "07:30",
                                           roomMgr, leaveMgr, err, tDay4 + 10));
        assert(!messMgr.updateMealDeadline("WRD-01", "Breakfast", "10:00", -1, "07:30",
                                           roomMgr, leaveMgr, err, tDay4 + 20)); // Dec 19 Breakfast 10:00 IST <= 15:00 IST!
        assert(!messMgr.updateMenuEntry("WRD-01", "Monday", "Lunch", "Stale ts", true,
                                        roomMgr, leaveMgr, err, tDay4 - 10));

        assert(roomMgr.removeStudentFromRoom("WRD-01", "STU-102", err, tDay4 + 60));
        assert(messMgr.updateMenuEntry("WRD-01", "Thursday", "Dinner", "=cmd|'/c calc'!A0 Pasta", true,
                                       roomMgr, leaveMgr, err, tDay4 + 120));
        assert(messMgr.updateMealDeadline("WRD-01", "Lunch", "08:30", 0, "12:30",
                                          roomMgr, leaveMgr, err, tDay4 + 180));

        // Verify valid messInitializedAt persisted on clean init without explicit writes (isolated check)
        {
            const std::string initTmp = "backend/tests/tmp_mess_init_persist";
            fs::remove_all(initTmp, ec);
            ComplaintManager iCmp(initTmp);
            RoomManager iRm(initTmp);
            LeaveManager iLv(initTmp);
            MessManager iMess1(initTmp);
            assert(iCmp.initialize(err) && iRm.initialize(err) && iLv.initialize(err));
            assert(iMess1.initialize(iRm, iLv, err, tInit));
            // Exit immediately without modifying Mess -> restart 2 days later must preserve tInit!
            MessManager iMess2(initTmp);
            assert(iMess2.initialize(iRm, iLv, err, tDay4));
            assert(iMess2.getInitializedAt() == tInit);
            assert(!iMess2.getFinalizedCounts().empty());
            fs::remove_all(initTmp, ec);
        }

        MealDemandSummary afterChangeLunch;
        assert(messMgr.getMealDemandSummary("2026-12-16", "Lunch", roomMgr, leaveMgr, afterChangeLunch, err, tDay4 + 200));
        assert(afterChangeLunch.finalized && afterChangeLunch.expectedCount == 2);

        // Thursday Dinner must STILL not be fabricated retroactively (watermark already passed tDay4)
        for (const auto& rec : messMgr.getFinalizedCounts("2026-12-17", "2026-12-17", "Dinner")) {
            assert(false && "Disabled historical slot must never be retroactively fabricated!");
            (void)rec;
        }

        // Formula-injection sanitization check on export (stored mess_menu keeps raw string)
        MessMenuEntry thuD;
        assert(messMgr.getMenuEntry("Thursday", "Dinner", thuD));
        assert(thuD.getMenuText() == "=cmd|'/c calc'!A0 Pasta");
        assert(CsvUtils::escapeFormulaField("=SUM(A1)") == "'=SUM(A1)");
        std::string exported = messMgr.exportFinalizedCountsReportCsv("2026-12-15", "2026-12-16");
        assert(exported.find("2026-12-16,Lunch,2,") != std::string::npos);
    }

    // 6. Restart persistence + mid-commit crash recovery preserving Complaint/Room/Leave keys
    {
        ComplaintManager cmpMgr(testDir);
        RoomManager roomMgr(testDir);
        LeaveManager leaveMgr(testDir);
        MessManager messMgr(testDir);
        assert(cmpMgr.initialize(err));
        assert(roomMgr.initialize(err));
        assert(leaveMgr.initialize(err));
        std::time_t tDay4Later = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-18T10:00:00Z", tDay4Later));
        assert(messMgr.initialize(roomMgr, leaveMgr, err, tDay4Later));
        assert(!messMgr.getFinalizedCounts().empty());

        messMgr.setSimulateMidCommitCrash(true);
        assert(!messMgr.optOutMeal("STU-101", "2026-12-20", "Lunch", err, tDay4Later + 60));
        messMgr.setSimulateMidCommitCrash(false);
        assert(fs::exists(testDir + "/.mess_commit_journal"));

        MessManager recovered(testDir);
        assert(recovered.initialize(roomMgr, leaveMgr, err, tDay4Later + 120));
        assert(!fs::exists(testDir + "/.mess_commit_journal"));
        bool opted = false;
        assert(recovered.hasStudentOptedOut("STU-101", "STU-101", "2026-12-20", "Lunch", opted, err) && !opted);
        std::string settings = readRaw(testDir + "/settings.csv");
        assert(settings.find("nextLeaveNum,1004") != std::string::npos);
        assert(settings.find("nextBlockNum,102") != std::string::npos);
        assert(settings.find("nextComplaintNum,1001") != std::string::npos);
    }

    // 7. Samples directory consistency check (verify all Day 4 & Day 5 sample CSVs load cleanly together)
    {
        const std::string sampleTmp = "backend/tests/tmp_samples_verify";
        fs::remove_all(sampleTmp, ec);
        fs::create_directories(sampleTmp, ec);
        for (const char* fname : {"hostel_blocks.csv", "rooms.csv", "room_allocations.csv",
                                  "room_transfers.csv", "mess_menu.csv", "meal_deadlines.csv",
                                  "meal_preferences.csv", "meal_counts.csv", "leave_requests.csv"}) {
            fs::copy_file(std::string("samples/") + fname, sampleTmp + "/" + fname,
                          fs::copy_options::overwrite_existing, ec);
            assert(!ec);
        }
        ComplaintManager sCmp(sampleTmp);
        RoomManager sRoom(sampleTmp);
        LeaveManager sLeave(sampleTmp);
        MessManager sMess(sampleTmp);
        std::time_t sampleNow = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-16T11:00:00Z", sampleNow));
        assert(sCmp.initialize(err));
        assert(sRoom.initialize(err));
        assert(sLeave.initialize(err));
        assert(sMess.initialize(sRoom, sLeave, err, sampleNow));

        // On 2026-12-17 Lunch, sample has LV-1001 (STU-101 approved) and STU-102 active -> 1 expected!
        MealDemandSummary sampleThuLunch;
        assert(sMess.getMealDemandSummary("2026-12-17", "Lunch", sRoom, sLeave, sampleThuLunch, err, sampleNow));
        assert(sampleThuLunch.eligibleResidents == 2 && sampleThuLunch.leaveExclusions == 1 && sampleThuLunch.expectedCount == 1);
        fs::remove_all(sampleTmp, ec);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_MESS_MANAGEMENT_TESTS_PASSED\n";
    return 0;
}
