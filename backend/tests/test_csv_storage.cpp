#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include "storage/CsvUtils.h"
#include "storage/ComplaintRepository.h"
#include "storage/RoomRepository.h"

namespace fs = std::filesystem;

static void writeRawFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
}

static std::string readRawFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open());
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main() {
    const std::string testDir = "backend/tests/tmp_csv_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    // 1. CSV escaping & parsing with commas, quotes, multiline descriptions, and UTF-8
    std::vector<std::string> fields = {
        "CMP-1001",
        "Line 1, with comma",
        "He said \"urgent\"!\nLine 2 here",
        "UTF-8 test: Block-B — αβγ"
    };
    std::string serialized = CsvUtils::serializeRow(fields);
    std::vector<std::vector<std::string>> parsedRows;
    std::string err;
    assert(CsvUtils::parseContent(serialized, parsedRows, err));
    assert(parsedRows.size() == 1 && parsedRows[0] == fields);

    // Malformed CSV rejection (unclosed quote & stray quote)
    assert(!CsvUtils::parseContent("a,\"unclosed\n", parsedRows, err));
    assert(!CsvUtils::parseContent("a,b\"c,d\n", parsedRows, err));

    // 2. ISO 8601 UTC timestamp round-trip and validation
    const std::time_t t0 = 1765800000;
    std::string iso = CsvUtils::formatIsoUtc(t0);
    assert(iso.size() == 20 && iso.back() == 'Z');
    std::time_t parsedTime = 0;
    assert(CsvUtils::parseIsoUtc(iso, parsedTime) && parsedTime == t0);
    assert(!CsvUtils::parseIsoUtc("2026-02-30T10:00:00Z", parsedTime)); // Invalid Feb 30
    assert(!CsvUtils::parseIsoUtc("not-a-timestamp", parsedTime));

    // 3. Missing directory/files initialization
    ComplaintRepository repo(testDir);
    std::vector<Complaint> complaints;
    std::vector<ComplaintEvent> events;
    int nextCmp = 0, nextEvt = 0;
    assert(repo.loadAll(complaints, events, nextCmp, nextEvt, err));
    assert(complaints.empty() && events.empty());
    assert(nextCmp == 1001 && nextEvt == 1001);
    assert(fs::exists(testDir + "/complaints.csv"));
    assert(fs::exists(testDir + "/complaint_history.csv"));
    assert(fs::exists(testDir + "/settings.csv"));

    // 4. Save and reload complaints with commas, quotes, newlines, and UTF-8
    Complaint c1("CMP-1001", "STU-101", "B-204", "Electrical", "Short circuit",
                 "Sparks, \"burning\" smell\nNear study desk — Block B", t0);
    assert(c1.isValid() && c1.isSafetyHazard());
    assert(c1.updateStatus("In Progress", "", t0 + 300));
    assert(c1.updateStatus("Resolved", "Replaced socket, tested OK", t0 + 900));

    Complaint c2("CMP-1002", "STU-102", "A-105", "Plumbing", "Other",
                 "Pipe noise at night", t0 + 100);
    assert(c2.isValid() && c2.getNeedsWardenReview());

    complaints.push_back(c1);
    complaints.push_back(c2);
    events.push_back(ComplaintEvent{"EVT-1001", "CMP-1001", "STU-101", "CREATED", "", "Pending", "Initial submission", t0});
    events.push_back(ComplaintEvent{"EVT-1002", "CMP-1001", "STU-101", "PRIORITY_ASSIGNED", "", "P1", "Rule-based safety hazard", t0});
    events.push_back(ComplaintEvent{"EVT-1003", "CMP-1001", "WRD-01", "STATUS_CHANGE", "Pending", "In Progress", "Work started", t0 + 300});
    events.push_back(ComplaintEvent{"EVT-1004", "CMP-1001", "WRD-01", "STATUS_CHANGE", "In Progress", "Resolved", "Replaced socket, tested OK", t0 + 900});
    events.push_back(ComplaintEvent{"EVT-1005", "CMP-1002", "STU-102", "CREATED", "", "Pending", "Initial submission", t0 + 100});

    assert(repo.saveAll(complaints, events, 1003, 1006, err));
    std::string savedSnapshot = readRawFile(testDir + "/complaints.csv");

    std::vector<Complaint> reloadedC;
    std::vector<ComplaintEvent> reloadedE;
    int rNextCmp = 0, rNextEvt = 0;
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(reloadedC.size() == 2 && reloadedE.size() == 5);
    assert(rNextCmp == 1003 && rNextEvt == 1006);
    assert(reloadedC[0].getDescription() == c1.getDescription());
    assert(reloadedC[0].getStatus() == "Resolved");
    assert(reloadedC[0].getStartedAt() == t0 + 300);
    assert(reloadedC[0].getResolvedAt() == t0 + 900);
    assert(reloadedC[0].isSafetyHazard());
    assert(reloadedC[1].getNeedsWardenReview());

    // 5. Failed file write leaves existing files intact
    repo.setSimulateWriteFailure(true);
    std::vector<Complaint> emptyList;
    assert(!repo.saveAll(emptyList, reloadedE, 9999, 9999, err));
    assert(readRawFile(testDir + "/complaints.csv") == savedSnapshot);
    repo.setSimulateWriteFailure(false);

    // 6. Malformed, empty, duplicate ID, and orphan history detection (no silent overwrite)
    // 6a. Orphan history reference
    std::string originalHistory = readRawFile(testDir + "/complaint_history.csv");
    writeRawFile(testDir + "/complaint_history.csv",
                 originalHistory + "EVT-9999,CMP-4040,STU-101,CREATED,,Pending,Orphan," + iso + "\n");
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    writeRawFile(testDir + "/complaint_history.csv", originalHistory);

    // 6b. Duplicate complaint ID in complaints.csv
    std::string badDup = savedSnapshot +
        "CMP-1001,STU-101,B-204,Cleaning,Routine room cleaning,Dup,P4,Pending,0,0," +
        iso + "," + CsvUtils::formatIsoUtc(t0 + 86400) + ",,," + iso + ",None\n";
    writeRawFile(testDir + "/complaints.csv", badDup);
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(readRawFile(testDir + "/complaints.csv") == badDup); // Not overwritten!

    // 6c. Empty (0-byte) CSV file rejected without overwrite
    writeRawFile(testDir + "/complaints.csv", "");
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(readRawFile(testDir + "/complaints.csv").empty());

    // Restore valid snapshot before recovery & settings tests
    writeRawFile(testDir + "/complaints.csv", savedSnapshot);
    writeRawFile(testDir + "/complaint_history.csv", originalHistory);

    // 7. Regression: Unrelated settings in settings.csv preserved when updating ID counters
    std::string settingsWithExtra = readRawFile(testDir + "/settings.csv") +
                                    "hostelName,Main Block\np1TargetMinutes,60\n";
    writeRawFile(testDir + "/settings.csv", settingsWithExtra);
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(repo.saveAll(reloadedC, reloadedE, 1010, 1020, err));
    std::string updatedSettings = readRawFile(testDir + "/settings.csv");
    assert(updatedSettings.find("hostelName,Main Block") != std::string::npos);
    assert(updatedSettings.find("p1TargetMinutes,60") != std::string::npos);
    assert(updatedSettings.find("nextComplaintNum,1010") != std::string::npos);
    assert(updatedSettings.find("nextEventNum,1020") != std::string::npos);

    // 8. Regression: Prevent silent recreation of missing history when complaints exist
    fs::remove(testDir + "/complaint_history.csv", ec);
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(!fs::exists(testDir + "/complaint_history.csv")); // Must NOT recreate empty file!
    assert(reloadedC.size() == 2); // Failed loadAll() did not corrupt caller's existing vector
    writeRawFile(testDir + "/complaint_history.csv", originalHistory);

    // 9. Regression: Mid-commit crash recovery via .commit_journal
    std::vector<Complaint> partialList = {reloadedC[0]};
    std::vector<ComplaintEvent> partialEvents = {reloadedE[0], reloadedE[1], reloadedE[2], reloadedE[3]};
    repo.setSimulateMidCommitCrash(true);
    assert(!repo.saveAll(partialList, partialEvents, 1099, 1099, err));
    repo.setSimulateMidCommitCrash(false);
    assert(fs::exists(testDir + "/.commit_journal"));

    // Startup loadAll() must detect .commit_journal and roll back complaints.csv to 2 records
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(!fs::exists(testDir + "/.commit_journal"));
    assert(reloadedC.size() == 2 && reloadedE.size() == 5);
    assert(rNextCmp == 1010 && rNextEvt == 1020);

    // 10. Regression: Failed backup restoration is detected and explicitly reported
    repo.setSimulateMidCommitCrash(true);
    assert(!repo.saveAll(partialList, partialEvents, 1099, 1099, err));
    repo.setSimulateMidCommitCrash(false);
    repo.setSimulateBackupRestoreFailure(true);
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(err.find("backup restore failure") != std::string::npos);
    repo.setSimulateBackupRestoreFailure(false);

    // Complete clean recovery once restore failure clears
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(reloadedC.size() == 2 && reloadedE.size() == 5);

    // 11. Regression: Duplicate keys in settings.csv are rejected without silent overwrite
    std::string validSettingsBeforeDup = readRawFile(testDir + "/settings.csv");
    writeRawFile(testDir + "/settings.csv", validSettingsBeforeDup + "nextComplaintNum,9999\n");
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(err.find("Duplicate") != std::string::npos);
    writeRawFile(testDir + "/settings.csv", validSettingsBeforeDup);

    // 12. Regression: Malformed settings backup is rejected without overwriting settings.csv
    std::string validSettingsCopy = readRawFile(testDir + "/settings.csv");
    writeRawFile(testDir + "/settings.csv.complaint.bak", "corrupt_header\nbad_row\n");
    writeRawFile(testDir + "/.commit_journal",
                 "STATE=COMMITTING\n" +
                 testDir + "/settings.csv|1|" + testDir + "/settings.csv.complaint.bak\n");
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(fs::exists(testDir + "/.commit_journal")); // Journal kept so recovery can retry
    assert(readRawFile(testDir + "/settings.csv") == validSettingsCopy); // Settings preserved

    // Fix the backup and retry recovery -> succeeds idempotently
    writeRawFile(testDir + "/settings.csv.complaint.bak", validSettingsCopy);
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(!fs::exists(testDir + "/.commit_journal"));

    // 13. Regression: Journal with unauthorized file path is rejected safely
    writeRawFile(testDir + "/outside.csv", "keep");
    writeRawFile(testDir + "/.commit_journal",
                 "STATE=COMMITTING\n" +
                 testDir + "/outside.csv|0\n");
    assert(!repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(err.find("unexpected file path") != std::string::npos);
    assert(fs::exists(testDir + "/outside.csv")); // Must NOT delete unrecognized file
    fs::remove(testDir + "/.commit_journal", ec);
    fs::remove(testDir + "/outside.csv", ec);

    // 14. Regression: Legacy 2-field journal format remains backward compatible
    writeRawFile(testDir + "/settings.csv.bak", validSettingsCopy);
    writeRawFile(testDir + "/.commit_journal",
                 "STATE=COMMITTING\n" + testDir + "/settings.csv|1\n");
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(!fs::exists(testDir + "/.commit_journal"));
    fs::remove(testDir + "/settings.csv.bak", ec);

    // 15. Regression: Cross-repository unresolved transaction check blocks concurrent settings writes
    RoomRepository roomRepo(testDir);
    std::vector<HostelBlock> rBlocks;
    std::vector<Room> rRooms;
    std::vector<RoomAllocation> rAllocs;
    std::vector<RoomTransferRequest> rTransfers;
    int nb = 0, nr = 0, na = 0, nt = 0;
    assert(roomRepo.loadAll(rBlocks, rRooms, rAllocs, rTransfers, nb, nr, na, nt, err));

    // Simulate unresolved Complaint crash before finishing settings.csv promotion
    repo.setSimulateMidCommitCrash(true);
    assert(!repo.saveAll(partialList, partialEvents, 1088, 1088, err));
    repo.setSimulateMidCommitCrash(false);
    assert(fs::exists(testDir + "/.commit_journal"));

    // RoomRepository must refuse saveAll while .commit_journal is unresolved
    assert(!roomRepo.saveAll(rBlocks, rRooms, rAllocs, rTransfers, nb, nr, na, nt, err));
    assert(err.find("unresolved") != std::string::npos);

    // Recover complaint transaction cleanly, then roomRepo.saveAll succeeds while preserving counters
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(roomRepo.saveAll(rBlocks, rRooms, rAllocs, rTransfers, nb, nr, na, nt, err));
    assert(repo.loadAll(reloadedC, reloadedE, rNextCmp, rNextEvt, err));
    assert(rNextCmp == 1010 && rNextEvt == 1020);

    fs::remove_all(testDir, ec);

    // Regression H-1: thread-safe concurrent CsvUtils::formatIsoUtc()
    {
        const std::vector<std::pair<std::time_t, std::string>> samples = {
            {1704067200, "2024-01-01T00:00:00Z"},
            {1735689599, "2024-12-31T23:59:59Z"},
            {1797638400, "2026-12-19T00:00:00Z"},
            {1797686542, "2026-12-19T13:22:22Z"}
        };
        assert(CsvUtils::formatIsoUtc(0).empty());
        assert(CsvUtils::formatIsoUtc(-10).empty());
        std::vector<std::thread> workers;
        for (int w = 0; w < 8; ++w) {
            workers.emplace_back([&, w]() {
                for (int iter = 0; iter < 1500; ++iter) {
                    const auto& item = samples[(static_cast<std::size_t>(w + iter)) % samples.size()];
                    assert(CsvUtils::formatIsoUtc(item.first) == item.second);
                }
            });
        }
        for (std::thread& th : workers) {
            th.join();
        }
    }

    std::cout << "ALL_CSV_STORAGE_TESTS_PASSED\n";
    return 0;
}
