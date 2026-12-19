#include "storage/RoomRepository.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> BLOCKS_HEADER = {"blockId", "name", "nodeId", "active"};
const std::vector<std::string> ROOMS_HEADER = {"roomId", "blockId", "roomNumber", "capacity", "active"};
const std::vector<std::string> ALLOCATIONS_HEADER = {"allocationId", "studentId", "roomId", "startAt", "endAt"};
const std::vector<std::string> TRANSFERS_HEADER = {
    "transferId", "studentId", "fromRoomId", "toRoomId", "reason",
    "status", "createdAt", "decidedAt", "decidedBy", "decisionNote"
};
const std::vector<std::string> SETTINGS_HEADER = {"key", "value"};

const std::vector<std::string> ROOM_OWNED_SETTING_KEYS = {
    "nextBlockNum", "nextRoomNum", "nextAllocationNum", "nextTransferNum"
};

bool isRoomOwnedSettingKey(const std::string& key) {
    for (const auto& k : ROOM_OWNED_SETTING_KEYS) {
        if (k == key) return true;
    }
    return false;
}

bool parseBoolFlag(const std::string& s, bool& outVal) {
    if (s == "1" || s == "true") {
        outVal = true;
        return true;
    }
    if (s == "0" || s == "false") {
        outVal = false;
        return true;
    }
    return false;
}

bool parsePositiveInt(const std::string& s, int& outVal) {
    if (s.empty()) {
        return false;
    }
    long long val = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
        val = val * 10 + (ch - '0');
        if (val > 1000000000LL) {
            return false;
        }
    }
    if (val <= 0) {
        return false;
    }
    outVal = static_cast<int>(val);
    return true;
}

int extractIdSuffix(const std::string& id, const std::string& prefix) {
    if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
        return 0;
    }
    int num = 0;
    if (!parsePositiveInt(id.substr(prefix.size()), num)) {
        return 0;
    }
    return num;
}

bool csvHasDataRows(const std::string& path,
                    const std::vector<std::string>& expectedHeader,
                    bool& outHasRows,
                    std::string& errorMessage) {
    outHasRows = false;
    std::string text;
    bool exists = false;
    if (!CsvUtils::readFile(path, text, exists, errorMessage)) {
        return false;
    }
    if (!exists) {
        return true;
    }
    if (text.empty()) {
        errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
        return false;
    }
    std::vector<std::vector<std::string>> rows;
    if (!CsvUtils::parseContent(text, rows, errorMessage)) {
        errorMessage = "In '" + path + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != expectedHeader) {
        errorMessage = "Invalid or missing header in '" + path + "'.";
        return false;
    }
    outHasRows = (rows.size() > 1);
    return true;
}

} // namespace

RoomRepository::RoomRepository(const std::string& dataDir)
    : dataDir(dataDir.empty() ? "data" : dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string RoomRepository::blocksPath() const { return dataDir + "/hostel_blocks.csv"; }
std::string RoomRepository::roomsPath() const { return dataDir + "/rooms.csv"; }
std::string RoomRepository::allocationsPath() const { return dataDir + "/room_allocations.csv"; }
std::string RoomRepository::transfersPath() const { return dataDir + "/room_transfers.csv"; }
std::string RoomRepository::settingsPath() const { return dataDir + "/settings.csv"; }
std::string RoomRepository::journalPath() const { return dataDir + "/.room_commit_journal"; }

void RoomRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void RoomRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void RoomRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::string RoomRepository::serializeBlocks(const std::vector<HostelBlock>& blocks) {
    std::string out = CsvUtils::serializeRow(BLOCKS_HEADER);
    for (const HostelBlock& b : blocks) {
        out += CsvUtils::serializeRow({
            b.getBlockId(), b.getName(), b.getNodeId(), b.isActive() ? "1" : "0"
        });
    }
    return out;
}

std::string RoomRepository::serializeRooms(const std::vector<Room>& rooms) {
    std::string out = CsvUtils::serializeRow(ROOMS_HEADER);
    for (const Room& r : rooms) {
        out += CsvUtils::serializeRow({
            r.getRoomId(), r.getBlockId(), r.getRoomNumber(),
            std::to_string(r.getCapacity()), r.isActive() ? "1" : "0"
        });
    }
    return out;
}

std::string RoomRepository::serializeAllocations(const std::vector<RoomAllocation>& allocations) {
    std::string out = CsvUtils::serializeRow(ALLOCATIONS_HEADER);
    for (const RoomAllocation& a : allocations) {
        out += CsvUtils::serializeRow({
            a.getAllocationId(), a.getStudentId(), a.getRoomId(),
            CsvUtils::formatIsoUtc(a.getStartAt()),
            CsvUtils::formatIsoUtc(a.getEndAt())
        });
    }
    return out;
}

std::string RoomRepository::serializeTransfers(const std::vector<RoomTransferRequest>& transfers) {
    std::string out = CsvUtils::serializeRow(TRANSFERS_HEADER);
    for (const RoomTransferRequest& t : transfers) {
        out += CsvUtils::serializeRow({
            t.getTransferId(), t.getStudentId(), t.getFromRoomId(), t.getToRoomId(),
            t.getReason(), t.getStatus(),
            CsvUtils::formatIsoUtc(t.getCreatedAt()),
            CsvUtils::formatIsoUtc(t.getDecidedAt()),
            t.getDecidedBy(), t.getDecisionNote()
        });
    }
    return out;
}

std::string RoomRepository::serializeSettings(
    int nextBlockNum,
    int nextRoomNum,
    int nextAllocationNum,
    int nextTransferNum,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow(SETTINGS_HEADER);
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    out += CsvUtils::serializeRow({"nextBlockNum", std::to_string(nextBlockNum)});
    out += CsvUtils::serializeRow({"nextRoomNum", std::to_string(nextRoomNum)});
    out += CsvUtils::serializeRow({"nextAllocationNum", std::to_string(nextAllocationNum)});
    out += CsvUtils::serializeRow({"nextTransferNum", std::to_string(nextTransferNum)});
    return out;
}

bool RoomRepository::readExtraSettingsFromDisk(
    std::vector<std::pair<std::string, std::string>>& outExtra,
    std::string& errorMessage) const {
    outExtra.clear();
    std::error_code ec;
    if (!fs::exists(settingsPath(), ec)) {
        return true;
    }
    std::vector<std::pair<std::string, std::string>> allPairs;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allPairs, errorMessage)) {
        return false;
    }
    for (const auto& kv : allPairs) {
        if (!isRoomOwnedSettingKey(kv.first)) {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool RoomRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> permittedTargets = {
        blocksPath(), roomsPath(), allocationsPath(), transfersPath(), settingsPath()
    };
    return CsvUtils::recoverTransactionJournal(
        journalPath(),
        settingsPath(),
        permittedTargets,
        ROOM_OWNED_SETTING_KEYS,
        settingsPath() + ".room.bak",
        simulateBackupRestoreFailureFlag,
        errorMessage);
}

bool RoomRepository::initializeMissingFiles(std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasBlocks = fs::exists(blocksPath(), ec);
    const bool hasRooms = fs::exists(roomsPath(), ec);
    const bool hasAllocs = fs::exists(allocationsPath(), ec);
    const bool hasTransfers = fs::exists(transfersPath(), ec);
    const bool hasSettings = fs::exists(settingsPath(), ec);

    // Consistency guards against missing dependent CSVs
    if (!hasBlocks && hasRooms) {
        bool roomsHaveRows = false;
        if (!csvHasDataRows(roomsPath(), ROOMS_HEADER, roomsHaveRows, errorMessage)) {
            return false;
        }
        if (roomsHaveRows) {
            errorMessage = "Inconsistency error: '" + roomsPath() +
                           "' has records, but '" + blocksPath() + "' is missing.";
            return false;
        }
    }

    if (!hasRooms && (hasAllocs || hasTransfers)) {
        bool allocHasRows = false, trfHasRows = false;
        if (hasAllocs && !csvHasDataRows(allocationsPath(), ALLOCATIONS_HEADER, allocHasRows, errorMessage)) {
            return false;
        }
        if (hasTransfers && !csvHasDataRows(transfersPath(), TRANSFERS_HEADER, trfHasRows, errorMessage)) {
            return false;
        }
        if (allocHasRows || trfHasRows) {
            errorMessage = "Inconsistency error: room allocation/transfer records exist, but '" +
                           roomsPath() + "' is missing.";
            return false;
        }
    }

    if (hasRooms && !hasAllocs) {
        bool roomsHaveRows = false;
        if (!csvHasDataRows(roomsPath(), ROOMS_HEADER, roomsHaveRows, errorMessage)) {
            return false;
        }
        if (roomsHaveRows) {
            errorMessage = "Inconsistency error: '" + roomsPath() +
                           "' exists with records, but '" + allocationsPath() + "' is missing.";
            return false;
        }
    }

    if (!hasBlocks && !CsvUtils::writeFileSafely(blocksPath(), CsvUtils::serializeRow(BLOCKS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasRooms && !CsvUtils::writeFileSafely(roomsPath(), CsvUtils::serializeRow(ROOMS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasAllocs && !CsvUtils::writeFileSafely(allocationsPath(), CsvUtils::serializeRow(ALLOCATIONS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasTransfers && !CsvUtils::writeFileSafely(transfersPath(), CsvUtils::serializeRow(TRANSFERS_HEADER), errorMessage)) {
        return false;
    }
    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".room_commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize settings.csv while another module has an unresolved transaction (" +
                           otherJournal + ").";
            return false;
        }
        if (!CsvUtils::writeFileSafely(settingsPath(),
                                       serializeSettings(101, 1001, 1001, 1001, {}),
                                       errorMessage)) {
            return false;
        }
    }
    return true;
}

bool RoomRepository::loadAll(std::vector<HostelBlock>& outBlocks,
                             std::vector<Room>& outRooms,
                             std::vector<RoomAllocation>& outAllocations,
                             std::vector<RoomTransferRequest>& outTransfers,
                             int& outNextBlockNum,
                             int& outNextRoomNum,
                             int& outNextAllocationNum,
                             int& outNextTransferNum,
                             std::string& errorMessage) const {
    std::vector<HostelBlock> tempBlocks;
    std::vector<Room> tempRooms;
    std::vector<RoomAllocation> tempAllocs;
    std::vector<RoomTransferRequest> tempTransfers;
    errorMessage.clear();

    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }
    if (!initializeMissingFiles(errorMessage)) {
        return false;
    }

    auto readAndParse = [&](const std::string& path,
                            const std::vector<std::string>& header,
                            std::vector<std::vector<std::string>>& rows) -> bool {
        std::string txt;
        bool ex = false;
        if (!CsvUtils::readFile(path, txt, ex, errorMessage)) return false;
        if (txt.empty()) {
            errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
            return false;
        }
        if (!CsvUtils::parseContent(txt, rows, errorMessage)) {
            errorMessage = "In '" + path + "': " + errorMessage;
            return false;
        }
        if (rows.empty() || rows[0] != header) {
            errorMessage = "Invalid or missing header in '" + path + "'.";
            return false;
        }
        return true;
    };

    // 1. Load hostel_blocks.csv
    std::vector<std::vector<std::string>> blockRows;
    if (!readAndParse(blocksPath(), BLOCKS_HEADER, blockRows)) return false;

    std::unordered_map<std::string, bool> blockActiveById;
    std::unordered_set<std::string> seenBlockNames;
    int maxBlockNum = 100;

    for (std::size_t r = 1; r < blockRows.size(); ++r) {
        const auto& row = blockRows[r];
        if (row.size() != BLOCKS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + blocksPath() + "'.";
            return false;
        }
        bool isActive = false;
        if (!parseBoolFlag(row[3], isActive)) {
            errorMessage = "Invalid active flag at row " + std::to_string(r + 1) + " in '" + blocksPath() + "'.";
            return false;
        }
        if (blockActiveById.count(row[0]) > 0) {
            errorMessage = "Duplicate blockId '" + row[0] + "' in '" + blocksPath() + "'.";
            return false;
        }
        if (seenBlockNames.count(row[1]) > 0) {
            errorMessage = "Duplicate block name '" + row[1] + "' in '" + blocksPath() + "'.";
            return false;
        }
        HostelBlock b(row[0], row[1], row[2], isActive);
        if (!b.isValid()) {
            errorMessage = "Invalid block record at row " + std::to_string(r + 1) + " in '" + blocksPath() + "'.";
            return false;
        }
        blockActiveById[row[0]] = isActive;
        seenBlockNames.insert(row[1]);
        maxBlockNum = std::max(maxBlockNum, extractIdSuffix(row[0], "BLK-"));
        tempBlocks.push_back(b);
    }

    // 2. Load rooms.csv
    std::vector<std::vector<std::string>> roomRows;
    if (!readAndParse(roomsPath(), ROOMS_HEADER, roomRows)) return false;

    std::unordered_map<std::string, std::size_t> roomIndexById;
    std::unordered_set<std::string> seenBlockRoomKeys;
    int maxRoomNum = 1000;

    for (std::size_t r = 1; r < roomRows.size(); ++r) {
        const auto& row = roomRows[r];
        if (row.size() != ROOMS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + roomsPath() + "'.";
            return false;
        }
        int capacity = 0;
        bool isActive = false;
        if (!parsePositiveInt(row[3], capacity) || !parseBoolFlag(row[4], isActive)) {
            errorMessage = "Invalid capacity/active flag at row " + std::to_string(r + 1) + " in '" + roomsPath() + "'.";
            return false;
        }
        if (roomIndexById.count(row[0]) > 0) {
            errorMessage = "Duplicate roomId '" + row[0] + "' in '" + roomsPath() + "'.";
            return false;
        }
        if (blockActiveById.count(row[1]) == 0) {
            errorMessage = "Room '" + row[0] + "' references missing block '" + row[1] + "'.";
            return false;
        }
        std::string compositeKey = row[1] + "|" + row[2];
        if (seenBlockRoomKeys.count(compositeKey) > 0) {
            errorMessage = "Duplicate room number '" + row[2] + "' in block '" + row[1] + "'.";
            return false;
        }
        Room room = Room::fromStorage(row[0], row[1], row[2], capacity, isActive);
        if (!room.isValid()) {
            errorMessage = "Invalid room record at row " + std::to_string(r + 1) + " in '" + roomsPath() + "'.";
            return false;
        }
        roomIndexById[row[0]] = tempRooms.size();
        seenBlockRoomKeys.insert(compositeKey);
        maxRoomNum = std::max(maxRoomNum, extractIdSuffix(row[0], "RM-"));
        tempRooms.push_back(room);
    }

    // 3. Load room_allocations.csv and reconstruct room occupancy
    std::vector<std::vector<std::string>> allocRows;
    if (!readAndParse(allocationsPath(), ALLOCATIONS_HEADER, allocRows)) return false;

    std::unordered_set<std::string> seenAllocIds;
    std::unordered_set<std::string> activeStudentIds;
    int maxAllocNum = 1000;

    for (std::size_t r = 1; r < allocRows.size(); ++r) {
        const auto& row = allocRows[r];
        if (row.size() != ALLOCATIONS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + allocationsPath() + "'.";
            return false;
        }
        if (seenAllocIds.count(row[0]) > 0) {
            errorMessage = "Duplicate allocationId '" + row[0] + "' in '" + allocationsPath() + "'.";
            return false;
        }
        auto roomIt = roomIndexById.find(row[2]);
        if (roomIt == roomIndexById.end()) {
            errorMessage = "Allocation '" + row[0] + "' references missing room '" + row[2] + "'.";
            return false;
        }
        std::time_t startAt = 0, endAt = 0;
        if (!CsvUtils::parseIsoUtc(row[3], startAt)) {
            errorMessage = "Invalid startAt at row " + std::to_string(r + 1) + " in '" + allocationsPath() + "'.";
            return false;
        }
        if (!row[4].empty() && !CsvUtils::parseIsoUtc(row[4], endAt)) {
            errorMessage = "Invalid endAt at row " + std::to_string(r + 1) + " in '" + allocationsPath() + "'.";
            return false;
        }

        RoomAllocation alloc(row[0], row[1], row[2], startAt, endAt);
        if (!alloc.isValid()) {
            errorMessage = "Invalid allocation record '" + row[0] + "' in '" + allocationsPath() + "'.";
            return false;
        }

        if (alloc.isActive()) {
            if (activeStudentIds.count(alloc.getStudentId()) > 0) {
                errorMessage = "Student '" + alloc.getStudentId() + "' has multiple active room allocations.";
                return false;
            }
            Room& rm = tempRooms[roomIt->second];
            if (!rm.isActive() || !blockActiveById[rm.getBlockId()]) {
                errorMessage = "Active allocation '" + row[0] + "' points to an inactive room or block.";
                return false;
            }
            if (!rm.restoreOccupant(alloc.getStudentId())) {
                errorMessage = "Room '" + rm.getRoomId() + "' exceeds capacity during allocation reconstruction.";
                return false;
            }
            activeStudentIds.insert(alloc.getStudentId());
        }

        seenAllocIds.insert(row[0]);
        maxAllocNum = std::max(maxAllocNum, extractIdSuffix(row[0], "ALLOC-"));
        tempAllocs.push_back(alloc);
    }

    // 4. Load room_transfers.csv
    std::vector<std::vector<std::string>> transferRows;
    if (!readAndParse(transfersPath(), TRANSFERS_HEADER, transferRows)) return false;

    std::unordered_set<std::string> seenTransferIds;
    std::unordered_set<std::string> pendingTransferStudents;
    int maxTransferNum = 1000;

    for (std::size_t r = 1; r < transferRows.size(); ++r) {
        const auto& row = transferRows[r];
        if (row.size() != TRANSFERS_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + transfersPath() + "'.";
            return false;
        }
        if (seenTransferIds.count(row[0]) > 0) {
            errorMessage = "Duplicate transferId '" + row[0] + "' in '" + transfersPath() + "'.";
            return false;
        }
        if (roomIndexById.count(row[2]) == 0 || roomIndexById.count(row[3]) == 0) {
            errorMessage = "Transfer '" + row[0] + "' references missing from/to room.";
            return false;
        }
        std::time_t createdAt = 0, decidedAt = 0;
        if (!CsvUtils::parseIsoUtc(row[6], createdAt)) {
            errorMessage = "Invalid createdAt at row " + std::to_string(r + 1) + " in '" + transfersPath() + "'.";
            return false;
        }
        if (!row[7].empty() && !CsvUtils::parseIsoUtc(row[7], decidedAt)) {
            errorMessage = "Invalid decidedAt at row " + std::to_string(r + 1) + " in '" + transfersPath() + "'.";
            return false;
        }

        RoomTransferRequest trf = RoomTransferRequest::restoreFromRecord(
            row[0], row[1], row[2], row[3], row[4], row[5],
            createdAt, decidedAt, row[8], row[9]);
        if (!trf.isValid()) {
            errorMessage = "Invalid transfer record '" + row[0] + "' in '" + transfersPath() + "'.";
            return false;
        }
        if (trf.isPending()) {
            if (pendingTransferStudents.count(trf.getStudentId()) > 0) {
                errorMessage = "Student '" + trf.getStudentId() + "' has multiple pending transfer requests.";
                return false;
            }
            if (activeStudentIds.count(trf.getStudentId()) == 0) {
                errorMessage = "Pending transfer '" + trf.getTransferId() +
                               "' exists for student '" + trf.getStudentId() + "' without active allocation.";
                return false;
            }
            pendingTransferStudents.insert(trf.getStudentId());
        }

        seenTransferIds.insert(row[0]);
        maxTransferNum = std::max(maxTransferNum, extractIdSuffix(row[0], "TRF-"));
        tempTransfers.push_back(trf);
    }

    // 5. Load settings.csv while preserving unrelated keys (including Complaint counters)
    std::vector<std::pair<std::string, std::string>> allSettings;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allSettings, errorMessage)) {
        return false;
    }

    int persistedBlk = 101, persistedRm = 1001, persistedAlloc = 1001, persistedTrf = 1001;
    std::vector<std::pair<std::string, std::string>> extraSettings;

    for (const auto& kv : allSettings) {
        if (kv.first == "nextBlockNum") {
            if (!parsePositiveInt(kv.second, persistedBlk)) {
                errorMessage = "Invalid nextBlockNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextRoomNum") {
            if (!parsePositiveInt(kv.second, persistedRm)) {
                errorMessage = "Invalid nextRoomNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextAllocationNum") {
            if (!parsePositiveInt(kv.second, persistedAlloc)) {
                errorMessage = "Invalid nextAllocationNum in '" + settingsPath() + "'.";
                return false;
            }
        } else if (kv.first == "nextTransferNum") {
            if (!parsePositiveInt(kv.second, persistedTrf)) {
                errorMessage = "Invalid nextTransferNum in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    cachedExtraSettings = extraSettings;
    outBlocks.swap(tempBlocks);
    outRooms.swap(tempRooms);
    outAllocations.swap(tempAllocs);
    outTransfers.swap(tempTransfers);
    outNextBlockNum = std::max(persistedBlk, maxBlockNum + 1);
    outNextRoomNum = std::max(persistedRm, maxRoomNum + 1);
    outNextAllocationNum = std::max(persistedAlloc, maxAllocNum + 1);
    outNextTransferNum = std::max(persistedTrf, maxTransferNum + 1);
    return true;
}

bool RoomRepository::saveAll(const std::vector<HostelBlock>& blocks,
                             const std::vector<Room>& rooms,
                             const std::vector<RoomAllocation>& allocations,
                             const std::vector<RoomTransferRequest>& transfers,
                             int nextBlockNum,
                             int nextRoomNum,
                             int nextAllocationNum,
                             int nextTransferNum,
                             std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }

    std::string otherJournal;
    if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".room_commit_journal", otherJournal, errorMessage)) {
        return false;
    }
    if (!otherJournal.empty()) {
        errorMessage = "Cannot save room state while another module has an unresolved transaction (" +
                       otherJournal + ").";
        return false;
    }

    std::vector<std::pair<std::string, std::string>> extraSettings = cachedExtraSettings;
    if (fs::exists(settingsPath(), ec)) {
        std::vector<std::pair<std::string, std::string>> diskExtra;
        if (!readExtraSettingsFromDisk(diskExtra, errorMessage)) {
            return false;
        }
        extraSettings = diskExtra;
        cachedExtraSettings = diskExtra;
    }

    const std::string settingsPayload =
        serializeSettings(nextBlockNum, nextRoomNum, nextAllocationNum, nextTransferNum, extraSettings);

    const std::vector<CsvUtils::StagedFileSpec> files = {
        {blocksPath(), blocksPath() + ".tmp", blocksPath() + ".bak", serializeBlocks(blocks)},
        {roomsPath(), roomsPath() + ".tmp", roomsPath() + ".bak", serializeRooms(rooms)},
        {allocationsPath(), allocationsPath() + ".tmp", allocationsPath() + ".bak", serializeAllocations(allocations)},
        {transfersPath(), transfersPath() + ".tmp", transfersPath() + ".bak", serializeTransfers(transfers)},
        {settingsPath(), settingsPath() + ".room.tmp", settingsPath() + ".room.bak", settingsPayload}
    };

    return CsvUtils::executeStagedCommit(
        dataDir,
        ".room_commit_journal",
        settingsPath(),
        files,
        ROOM_OWNED_SETTING_KEYS,
        simulateWriteFailureFlag,
        simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag,
        errorMessage);
}
