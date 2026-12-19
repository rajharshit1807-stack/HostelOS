#include "managers/RoomManager.h"

#include <algorithm>
#include <cctype>

bool RoomManager::isBlank(const std::string& text) {
    for (char ch : text) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

std::string RoomManager::normalizeText(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    std::string out;
    for (std::size_t i = start; i < end; ++i) {
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    }
    return out;
}

std::string RoomManager::makeBlockRoomKey(const std::string& blockId, const std::string& roomNumber) {
    return blockId + "|" + normalizeText(roomNumber);
}

RoomManager::RoomManager(const std::string& dataDir)
    : repository(dataDir),
      nextBlockNum(101),
      nextRoomNum(1001),
      nextAllocationNum(1001),
      nextTransferNum(1001),
      initialized(false) {
    // Seed current demo user architecture IDs
    knownStudentIds.insert("STU-101");
    knownStudentIds.insert("STU-102");
    knownStudentIds.insert("STU-103");
    knownWardenIds.insert("WRD-01");
}

void RoomManager::registerKnownStudent(const std::string& studentId) {
    if (!isBlank(studentId)) {
        knownStudentIds.insert(studentId);
    }
}

void RoomManager::registerKnownWarden(const std::string& wardenId) {
    if (!isBlank(wardenId)) {
        knownWardenIds.insert(wardenId);
    }
}

bool RoomManager::isKnownStudent(const std::string& studentId) const {
    return knownStudentIds.count(studentId) > 0;
}

bool RoomManager::isKnownWarden(const std::string& wardenId) const {
    return knownWardenIds.count(wardenId) > 0;
}

void RoomManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

void RoomManager::setSimulateMidCommitCrash(bool shouldCrash) {
    repository.setSimulateMidCommitCrash(shouldCrash);
}

void RoomManager::setSimulateBackupRestoreFailure(bool shouldFail) {
    repository.setSimulateBackupRestoreFailure(shouldFail);
}

std::string RoomManager::generateBlockId() {
    std::string id;
    do {
        id = "BLK-" + std::to_string(nextBlockNum++);
    } while (blockIdIndex.contains(id));
    return id;
}

std::string RoomManager::generateRoomId() {
    std::string id;
    do {
        id = "RM-" + std::to_string(nextRoomNum++);
    } while (roomIdIndex.contains(id));
    return id;
}

std::string RoomManager::generateAllocationId() {
    std::string id;
    do {
        id = "ALLOC-" + std::to_string(nextAllocationNum++);
    } while (allocationIdIndex.contains(id));
    return id;
}

std::string RoomManager::generateTransferId() {
    std::string id;
    do {
        id = "TRF-" + std::to_string(nextTransferNum++);
    } while (transferIdIndex.contains(id));
    return id;
}

bool RoomManager::rebuildIndices(std::string& errorMessage) {
    blockIdIndex.clear();
    blockNameIndex.clear();
    roomIdIndex.clear();
    blockRoomCompositeIndex.clear();
    allocationIdIndex.clear();
    activeStudentAllocationIndex.clear();
    transferIdIndex.clear();

    for (std::size_t i = 0; i < blocks.size(); ++i) {
        blockIdIndex.insert(blocks[i].getBlockId(), i);
        blockNameIndex.insert(normalizeText(blocks[i].getName()), i);
    }

    for (std::size_t i = 0; i < rooms.size(); ++i) {
        rooms[i].clearOccupants();
        roomIdIndex.insert(rooms[i].getRoomId(), i);
        blockRoomCompositeIndex.insert(makeBlockRoomKey(rooms[i].getBlockId(), rooms[i].getRoomNumber()), i);
    }

    // Reconstruct room occupancy purely from active allocations
    for (std::size_t i = 0; i < allocations.size(); ++i) {
        const RoomAllocation& alloc = allocations[i];
        allocationIdIndex.insert(alloc.getAllocationId(), i);
        if (alloc.isActive()) {
            std::size_t rIdx = 0;
            if (!roomIdIndex.find(alloc.getRoomId(), rIdx)) {
                errorMessage = "Active allocation '" + alloc.getAllocationId() + "' references unknown room.";
                return false;
            }
            if (!activeStudentAllocationIndex.insert(alloc.getStudentId(), i)) {
                errorMessage = "Duplicate active allocation for student '" + alloc.getStudentId() + "'.";
                return false;
            }
            if (!rooms[rIdx].restoreOccupant(alloc.getStudentId())) {
                errorMessage = "Room '" + rooms[rIdx].getRoomId() + "' capacity exceeded during reconstruction.";
                return false;
            }
        }
    }

    for (std::size_t i = 0; i < transfers.size(); ++i) {
        transferIdIndex.insert(transfers[i].getTransferId(), i);
    }
    return true;
}

bool RoomManager::hasPendingTransferForRoom(const std::string& roomId) const {
    for (const RoomTransferRequest& trf : transfers) {
        if (trf.isPending() && (trf.getFromRoomId() == roomId || trf.getToRoomId() == roomId)) {
            return true;
        }
    }
    return false;
}

std::string RoomManager::getBlockNameById(const std::string& blockId) const {
    std::size_t idx = 0;
    if (blockIdIndex.find(blockId, idx)) {
        return blocks[idx].getName();
    }
    return blockId;
}

bool RoomManager::saveStateWithRollback(const std::vector<HostelBlock>& prevBlocks,
                                        const std::vector<Room>& prevRooms,
                                        const std::vector<RoomAllocation>& prevAllocations,
                                        const std::vector<RoomTransferRequest>& prevTransfers,
                                        int prevNextBlk,
                                        int prevNextRm,
                                        int prevNextAlloc,
                                        int prevNextTrf,
                                        std::string& errorMessage) {
    if (repository.saveAll(blocks, rooms, allocations, transfers,
                           nextBlockNum, nextRoomNum, nextAllocationNum, nextTransferNum,
                           errorMessage)) {
        return true;
    }

    blocks = prevBlocks;
    rooms = prevRooms;
    allocations = prevAllocations;
    transfers = prevTransfers;
    nextBlockNum = prevNextBlk;
    nextRoomNum = prevNextRm;
    nextAllocationNum = prevNextAlloc;
    nextTransferNum = prevNextTrf;
    std::string rbErr;
    rebuildIndices(rbErr);
    return false;
}

bool RoomManager::initialize(std::string& errorMessage) {
    std::vector<HostelBlock> loadedBlocks;
    std::vector<Room> loadedRooms;
    std::vector<RoomAllocation> loadedAllocs;
    std::vector<RoomTransferRequest> loadedTransfers;
    int loadedBlk = 101, loadedRm = 1001, loadedAlloc = 1001, loadedTrf = 1001;

    if (!repository.loadAll(loadedBlocks, loadedRooms, loadedAllocs, loadedTransfers,
                            loadedBlk, loadedRm, loadedAlloc, loadedTrf, errorMessage)) {
        initialized = false;
        return false;
    }

    blocks.swap(loadedBlocks);
    rooms.swap(loadedRooms);
    allocations.swap(loadedAllocs);
    transfers.swap(loadedTransfers);
    nextBlockNum = loadedBlk;
    nextRoomNum = loadedRm;
    nextAllocationNum = loadedAlloc;
    nextTransferNum = loadedTrf;

    if (!rebuildIndices(errorMessage)) {
        initialized = false;
        return false;
    }

    initialized = true;
    return true;
}

bool RoomManager::isInitialized() const { return initialized; }
std::size_t RoomManager::totalBlocks() const { return blocks.size(); }
std::size_t RoomManager::totalRooms() const { return rooms.size(); }
std::size_t RoomManager::totalAllocations() const { return allocations.size(); }
std::size_t RoomManager::totalTransfers() const { return transfers.size(); }

int RoomManager::getTotalActiveCapacity() const {
    int sum = 0;
    for (const Room& r : rooms) {
        if (r.isActive()) {
            std::size_t bIdx = 0;
            if (blockIdIndex.find(r.getBlockId(), bIdx) && blocks[bIdx].isActive()) {
                sum += r.getCapacity();
            }
        }
    }
    return sum;
}

int RoomManager::getTotalOccupiedBeds() const {
    int sum = 0;
    for (const Room& r : rooms) {
        if (r.isActive()) {
            std::size_t bIdx = 0;
            if (blockIdIndex.find(r.getBlockId(), bIdx) && blocks[bIdx].isActive()) {
                sum += r.getOccupiedCount();
            }
        }
    }
    return sum;
}

int RoomManager::getTotalAvailableBeds() const {
    int avail = getTotalActiveCapacity() - getTotalOccupiedBeds();
    return avail > 0 ? avail : 0;
}

bool RoomManager::createBlock(const std::string& wardenId,
                              const std::string& blockName,
                              std::string& outBlockId,
                              std::string& errorMessage) {
    outBlockId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (isBlank(blockName)) {
        errorMessage = "Block name cannot be empty.";
        return false;
    }
    if (blockNameIndex.contains(normalizeText(blockName))) {
        errorMessage = "Hostel block '" + blockName + "' already exists.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    std::string blkId = generateBlockId();
    HostelBlock b(blkId, blockName, "", true);
    blocks.push_back(b);
    blockIdIndex.insert(blkId, blocks.size() - 1);
    blockNameIndex.insert(normalizeText(blockName), blocks.size() - 1);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    outBlockId = blkId;
    return true;
}

bool RoomManager::setBlockActive(const std::string& wardenId,
                                 const std::string& blockId,
                                 bool active,
                                 std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t bIdx = 0;
    if (!blockIdIndex.find(blockId, bIdx)) {
        errorMessage = "Block ID '" + blockId + "' not found.";
        return false;
    }
    if (!active) {
        for (const Room& r : rooms) {
            if (r.getBlockId() == blockId) {
                if (r.getOccupiedCount() > 0) {
                    errorMessage = "Cannot deactivate block '" + blockId + "': room '" +
                                   r.getRoomId() + "' still has occupants.";
                    return false;
                }
                if (hasPendingTransferForRoom(r.getRoomId())) {
                    errorMessage = "Cannot deactivate block '" + blockId + "': room '" +
                                   r.getRoomId() + "' has pending transfer requests.";
                    return false;
                }
            }
        }
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    blocks[bIdx].setActive(active);
    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

bool RoomManager::setBlockNodeId(const std::string& wardenId,
                                 const std::string& blockId,
                                 const std::string& nodeId,
                                 std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t bIdx = 0;
    if (!blockIdIndex.find(blockId, bIdx)) {
        errorMessage = "Block ID '" + blockId + "' not found.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    blocks[bIdx].setNodeId(nodeId);
    return saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                                 pBlk, pRm, pAl, pTr, errorMessage);
}

bool RoomManager::createRoom(const std::string& wardenId,
                             const std::string& blockId,
                             const std::string& roomNumber,
                             int capacity,
                             std::string& outRoomId,
                             std::string& errorMessage) {
    outRoomId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t bIdx = 0;
    if (!blockIdIndex.find(blockId, bIdx)) {
        errorMessage = "Block ID '" + blockId + "' not found.";
        return false;
    }
    if (!blocks[bIdx].isActive()) {
        errorMessage = "Cannot create room in inactive block '" + blockId + "'.";
        return false;
    }
    if (isBlank(roomNumber)) {
        errorMessage = "Room number cannot be empty.";
        return false;
    }
    if (capacity < Room::MIN_CAPACITY || capacity > Room::MAX_CAPACITY) {
        errorMessage = "Room capacity must be an integer between 1 and 6 beds.";
        return false;
    }
    std::string compKey = makeBlockRoomKey(blockId, roomNumber);
    if (blockRoomCompositeIndex.contains(compKey)) {
        errorMessage = "Room '" + roomNumber + "' already exists in block '" + blockId + "'.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    std::string rmId = generateRoomId();
    Room newRoom(rmId, blockId, roomNumber, capacity, true);
    rooms.push_back(newRoom);
    roomIdIndex.insert(rmId, rooms.size() - 1);
    blockRoomCompositeIndex.insert(compKey, rooms.size() - 1);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    outRoomId = rmId;
    return true;
}

bool RoomManager::updateRoomCapacity(const std::string& wardenId,
                                     const std::string& roomId,
                                     int newCapacity,
                                     std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t rIdx = 0;
    if (!roomIdIndex.find(roomId, rIdx)) {
        errorMessage = "Room ID '" + roomId + "' not found.";
        return false;
    }
    if (newCapacity < Room::MIN_CAPACITY || newCapacity > Room::MAX_CAPACITY) {
        errorMessage = "Room capacity must be an integer between 1 and 6 beds.";
        return false;
    }
    if (newCapacity < rooms[rIdx].getOccupiedCount()) {
        errorMessage = "Cannot reduce capacity below current occupancy (" +
                       std::to_string(rooms[rIdx].getOccupiedCount()) + ").";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    rooms[rIdx].setCapacity(newCapacity);
    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

bool RoomManager::updateRoomNumber(const std::string& wardenId,
                                   const std::string& roomId,
                                   const std::string& newRoomNumber,
                                   std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t rIdx = 0;
    if (!roomIdIndex.find(roomId, rIdx)) {
        errorMessage = "Room ID '" + roomId + "' not found.";
        return false;
    }
    if (isBlank(newRoomNumber)) {
        errorMessage = "New room number cannot be empty.";
        return false;
    }

    std::string newKey = makeBlockRoomKey(rooms[rIdx].getBlockId(), newRoomNumber);
    std::size_t existingIdx = 0;
    if (blockRoomCompositeIndex.find(newKey, existingIdx) && existingIdx != rIdx) {
        errorMessage = "Room '" + newRoomNumber + "' already exists in block '" +
                       rooms[rIdx].getBlockId() + "'.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    std::string oldKey = makeBlockRoomKey(rooms[rIdx].getBlockId(), rooms[rIdx].getRoomNumber());
    rooms[rIdx].setRoomNumber(newRoomNumber);
    blockRoomCompositeIndex.remove(oldKey);
    blockRoomCompositeIndex.insert(newKey, rIdx);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

bool RoomManager::setRoomActive(const std::string& wardenId,
                                const std::string& roomId,
                                bool active,
                                std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    std::size_t rIdx = 0;
    if (!roomIdIndex.find(roomId, rIdx)) {
        errorMessage = "Room ID '" + roomId + "' not found.";
        return false;
    }
    if (!active) {
        if (rooms[rIdx].getOccupiedCount() > 0) {
            errorMessage = "Cannot deactivate occupied room '" + roomId + "'.";
            return false;
        }
        if (hasPendingTransferForRoom(roomId)) {
            errorMessage = "Cannot deactivate room '" + roomId + "' while transfer requests are pending.";
            return false;
        }
    } else {
        std::size_t bIdx = 0;
        if (!blockIdIndex.find(rooms[rIdx].getBlockId(), bIdx) || !blocks[bIdx].isActive()) {
            errorMessage = "Cannot activate room '" + roomId + "': parent hostel block is inactive.";
            return false;
        }
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    rooms[rIdx].setActive(active);
    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

bool RoomManager::allocateStudent(const std::string& wardenId,
                                  const std::string& studentId,
                                  const std::string& roomId,
                                  std::string& outAllocationId,
                                  std::string& errorMessage,
                                  std::time_t now) {
    outAllocationId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid allocation timestamp.";
        return false;
    }

    std::size_t rIdx = 0;
    if (!roomIdIndex.find(roomId, rIdx)) {
        errorMessage = "Room ID '" + roomId + "' not found.";
        return false;
    }
    if (!rooms[rIdx].isActive()) {
        errorMessage = "Room '" + roomId + "' is inactive.";
        return false;
    }
    std::size_t bIdx = 0;
    if (!blockIdIndex.find(rooms[rIdx].getBlockId(), bIdx) || !blocks[bIdx].isActive()) {
        errorMessage = "Cannot allocate to room '" + roomId + "': its hostel block is inactive.";
        return false;
    }
    if (activeStudentAllocationIndex.contains(studentId)) {
        errorMessage = "Student '" + studentId + "' already has an active room allocation.";
        return false;
    }
    if (rooms[rIdx].isFull()) {
        errorMessage = "Room '" + roomId + "' is already full.";
        return false;
    }

    // Prevent backdated allocations earlier than the student's previous ended allocation
    for (const RoomAllocation& prev : allocations) {
        if (prev.getStudentId() == studentId && prev.getEndAt() > now) {
            errorMessage = "Allocation timestamp cannot precede student's previous allocation end time.";
            return false;
        }
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    std::string allocId = generateAllocationId();
    RoomAllocation alloc(allocId, studentId, roomId, now, 0);
    allocations.push_back(alloc);
    std::size_t aIdx = allocations.size() - 1;
    allocationIdIndex.insert(allocId, aIdx);
    activeStudentAllocationIndex.insert(studentId, aIdx);
    rooms[rIdx].addOccupant(studentId);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    outAllocationId = allocId;
    return true;
}

bool RoomManager::removeStudentFromRoom(const std::string& wardenId,
                                        const std::string& studentId,
                                        std::string& errorMessage,
                                        std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid termination timestamp.";
        return false;
    }

    std::size_t aIdx = 0;
    if (!activeStudentAllocationIndex.find(studentId, aIdx)) {
        errorMessage = "Student '" + studentId + "' does not have an active room allocation.";
        return false;
    }
    if (now < allocations[aIdx].getStartAt()) {
        errorMessage = "Termination timestamp cannot be earlier than allocation start time.";
        return false;
    }

    // Validate timestamp against any pending transfer request for this student
    for (const RoomTransferRequest& trf : transfers) {
        if (trf.getStudentId() == studentId && trf.isPending() && now < trf.getCreatedAt()) {
            errorMessage = "Termination timestamp cannot be earlier than pending transfer request time.";
            return false;
        }
    }

    std::size_t rIdx = 0;
    if (!roomIdIndex.find(allocations[aIdx].getRoomId(), rIdx)) {
        errorMessage = "Internal error: allocated room missing.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    allocations[aIdx].terminate(now);
    rooms[rIdx].removeOccupant(studentId);
    activeStudentAllocationIndex.remove(studentId);

    // Auto-close any pending transfer request so no orphaned/unusable pending request remains
    for (RoomTransferRequest& trf : transfers) {
        if (trf.getStudentId() == studentId && trf.isPending()) {
            trf.reject(wardenId, "Auto-closed: student room allocation terminated", now);
        }
    }

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

bool RoomManager::requestTransfer(const std::string& studentId,
                                  const std::string& toRoomId,
                                  const std::string& reason,
                                  std::string& outTransferId,
                                  std::string& errorMessage,
                                  std::time_t now) {
    outTransferId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownStudent(studentId)) {
        errorMessage = "Unknown student ID '" + studentId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid transfer request timestamp.";
        return false;
    }
    if (isBlank(reason)) {
        errorMessage = "A non-empty transfer reason is required.";
        return false;
    }

    std::size_t aIdx = 0;
    if (!activeStudentAllocationIndex.find(studentId, aIdx)) {
        errorMessage = "You must have an active room allocation before requesting a transfer.";
        return false;
    }
    if (now < allocations[aIdx].getStartAt()) {
        errorMessage = "Transfer request timestamp cannot precede your current allocation start time.";
        return false;
    }

    std::string fromRoomId = allocations[aIdx].getRoomId();
    if (fromRoomId == toRoomId) {
        errorMessage = "Same-room transfer is not allowed.";
        return false;
    }

    std::size_t toRIdx = 0;
    if (!roomIdIndex.find(toRoomId, toRIdx)) {
        errorMessage = "Target room ID '" + toRoomId + "' not found.";
        return false;
    }
    if (!rooms[toRIdx].isActive()) {
        errorMessage = "Target room '" + toRoomId + "' is inactive.";
        return false;
    }
    std::size_t toBIdx = 0;
    if (!blockIdIndex.find(rooms[toRIdx].getBlockId(), toBIdx) || !blocks[toBIdx].isActive()) {
        errorMessage = "Target room '" + toRoomId + "' belongs to an inactive hostel block.";
        return false;
    }
    if (rooms[toRIdx].isFull()) {
        errorMessage = "Target room '" + toRoomId + "' is currently full.";
        return false;
    }

    for (const RoomTransferRequest& existing : transfers) {
        if (existing.getStudentId() == studentId && existing.isPending()) {
            errorMessage = "Duplicate transfer request blocked: you already have a pending request (" +
                           existing.getTransferId() + ").";
            return false;
        }
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    std::string trfId = generateTransferId();
    RoomTransferRequest req(trfId, studentId, fromRoomId, toRoomId, reason, now);
    transfers.push_back(req);
    transferIdIndex.insert(trfId, transfers.size() - 1);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    outTransferId = trfId;
    return true;
}

bool RoomManager::decideTransfer(const std::string& wardenId,
                                 const std::string& transferId,
                                 bool approve,
                                 const std::string& decisionNote,
                                 std::string& errorMessage,
                                 std::time_t now) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RoomManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (now <= 0) {
        errorMessage = "Invalid decision timestamp.";
        return false;
    }

    std::size_t tIdx = 0;
    if (!transferIdIndex.find(transferId, tIdx)) {
        errorMessage = "Transfer request '" + transferId + "' not found.";
        return false;
    }
    RoomTransferRequest& trf = transfers[tIdx];
    if (!trf.isPending()) {
        errorMessage = "Transfer request '" + transferId + "' has already been decided (" +
                       trf.getStatus() + ").";
        return false;
    }
    if (now < trf.getCreatedAt()) {
        errorMessage = "Decision timestamp cannot be earlier than request creation time.";
        return false;
    }

    if (!approve && isBlank(decisionNote)) {
        errorMessage = "A non-empty decision note is required when rejecting a transfer request.";
        return false;
    }

    const auto prevBlocks = blocks;
    const auto prevRooms = rooms;
    const auto prevAllocs = allocations;
    const auto prevTrfs = transfers;
    const int pBlk = nextBlockNum, pRm = nextRoomNum, pAl = nextAllocationNum, pTr = nextTransferNum;

    if (!approve) {
        trf.reject(wardenId, decisionNote, now);
        if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                                   pBlk, pRm, pAl, pTr, errorMessage)) {
            return false;
        }
        return true;
    }

    // Re-verify student's active allocation and destination room capacity at approval time
    std::size_t oldAllocIdx = 0;
    if (!activeStudentAllocationIndex.find(trf.getStudentId(), oldAllocIdx) ||
        allocations[oldAllocIdx].getRoomId() != trf.getFromRoomId()) {
        errorMessage = "Cannot approve transfer: student no longer holds active allocation in source room.";
        return false;
    }
    if (now < allocations[oldAllocIdx].getStartAt()) {
        errorMessage = "Decision timestamp cannot precede current allocation start time.";
        return false;
    }

    std::size_t fromRIdx = 0, toRIdx = 0, toBIdx = 0;
    if (!roomIdIndex.find(trf.getFromRoomId(), fromRIdx) ||
        !roomIdIndex.find(trf.getToRoomId(), toRIdx)) {
        errorMessage = "Source or destination room no longer exists.";
        return false;
    }
    if (!rooms[toRIdx].isActive() ||
        !blockIdIndex.find(rooms[toRIdx].getBlockId(), toBIdx) ||
        !blocks[toBIdx].isActive()) {
        errorMessage = "Cannot approve transfer: destination room or block is inactive.";
        return false;
    }
    if (rooms[toRIdx].isFull()) {
        errorMessage = "Cannot approve transfer: destination room '" + trf.getToRoomId() + "' is now full.";
        return false;
    }

    // Logical atomic transfer: end old allocation, create new allocation, update both rooms, mark Approved
    allocations[oldAllocIdx].terminate(now);
    rooms[fromRIdx].removeOccupant(trf.getStudentId());

    std::string newAllocId = generateAllocationId();
    RoomAllocation newAlloc(newAllocId, trf.getStudentId(), trf.getToRoomId(), now, 0);
    allocations.push_back(newAlloc);
    std::size_t newAllocIdx = allocations.size() - 1;
    allocationIdIndex.insert(newAllocId, newAllocIdx);
    activeStudentAllocationIndex.upsert(trf.getStudentId(), newAllocIdx);
    rooms[toRIdx].addOccupant(trf.getStudentId());
    trf.approve(wardenId, decisionNote, now);

    if (!saveStateWithRollback(prevBlocks, prevRooms, prevAllocs, prevTrfs,
                               pBlk, pRm, pAl, pTr, errorMessage)) {
        return false;
    }
    return true;
}

std::vector<RoomAvailabilityView> RoomManager::getPublicRooms(bool onlyAvailable,
                                                              const std::string& blockFilter,
                                                              const std::string& roomNumberFilter,
                                                              int minCapacity) const {
    std::vector<RoomAvailabilityView> result;
    std::string normBlock = normalizeText(blockFilter);
    std::string normRoomNo = normalizeText(roomNumberFilter);

    for (const Room& r : rooms) {
        std::size_t bIdx = 0;
        if (!blockIdIndex.find(r.getBlockId(), bIdx)) continue;
        const HostelBlock& b = blocks[bIdx];

        if (onlyAvailable && (!r.isActive() || !b.isActive() || r.getAvailableBeds() <= 0)) {
            continue;
        }
        if (!normBlock.empty() &&
            normalizeText(b.getBlockId()) != normBlock &&
            normalizeText(b.getName()) != normBlock) {
            continue;
        }
        if (!normRoomNo.empty() && normalizeText(r.getRoomNumber()) != normRoomNo) {
            continue;
        }
        if (minCapacity > 0 && r.getCapacity() < minCapacity) {
            continue;
        }
        result.push_back(r.toPublicView(b.getName()));
    }
    return result;
}

bool RoomManager::hasActiveAllocation(const std::string& studentId) const {
    return activeStudentAllocationIndex.contains(studentId);
}

bool RoomManager::getStudentActiveRoomDisplay(const std::string& studentId,
                                              std::string& outRoomDisplay,
                                              std::string& outRoomId) const {
    outRoomDisplay.clear();
    outRoomId.clear();
    if (!isKnownStudent(studentId)) {
        return false;
    }
    std::size_t aIdx = 0;
    if (!activeStudentAllocationIndex.find(studentId, aIdx)) {
        return false;
    }
    std::size_t rIdx = 0;
    if (!roomIdIndex.find(allocations[aIdx].getRoomId(), rIdx)) {
        return false;
    }
    const Room& r = rooms[rIdx];
    outRoomId = r.getRoomId();
    outRoomDisplay = getBlockNameById(r.getBlockId()) + " - " + r.getRoomNumber();
    return true;
}

bool RoomManager::getStudentActiveAllocation(const std::string& requestingStudentId,
                                             const std::string& targetStudentId,
                                             RoomAllocation& outAllocation,
                                             std::string& errorMessage) const {
    errorMessage.clear();
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students can only view their own room allocation.";
        return false;
    }
    std::size_t aIdx = 0;
    if (!activeStudentAllocationIndex.find(targetStudentId, aIdx)) {
        errorMessage = "You do not currently have an active room allocation.";
        return false;
    }
    outAllocation = allocations[aIdx];
    return true;
}

bool RoomManager::getStudentAllocationHistory(const std::string& requestingStudentId,
                                              const std::string& targetStudentId,
                                              std::vector<RoomAllocation>& outAllocations,
                                              std::string& errorMessage) const {
    outAllocations.clear();
    errorMessage.clear();
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students can only view their own allocation history.";
        return false;
    }
    for (const RoomAllocation& alloc : allocations) {
        if (alloc.getStudentId() == targetStudentId) {
            outAllocations.push_back(alloc);
        }
    }
    return true;
}

bool RoomManager::getStudentTransferHistory(const std::string& requestingStudentId,
                                            const std::string& targetStudentId,
                                            std::vector<RoomTransferRequest>& outTransfers,
                                            std::string& errorMessage) const {
    outTransfers.clear();
    errorMessage.clear();
    if (!isKnownStudent(requestingStudentId)) {
        errorMessage = "Unknown student ID '" + requestingStudentId + "'.";
        return false;
    }
    if (requestingStudentId != targetStudentId) {
        errorMessage = "Access denied: students can only view their own transfer requests.";
        return false;
    }
    for (const RoomTransferRequest& trf : transfers) {
        if (trf.getStudentId() == targetStudentId) {
            outTransfers.push_back(trf);
        }
    }
    return true;
}

std::vector<HostelBlock> RoomManager::getAllBlocks() const {
    return blocks;
}

std::vector<Room> RoomManager::getAllRoomsForWarden(bool onlyAvailable,
                                                    const std::string& blockFilter,
                                                    const std::string& roomNumberFilter,
                                                    int minCapacity) const {
    std::vector<Room> result;
    std::string normBlock = normalizeText(blockFilter);
    std::string normRoomNo = normalizeText(roomNumberFilter);

    for (const Room& r : rooms) {
        std::size_t bIdx = 0;
        if (!blockIdIndex.find(r.getBlockId(), bIdx)) continue;
        const HostelBlock& b = blocks[bIdx];

        if (onlyAvailable && (!r.isActive() || !b.isActive() || r.getAvailableBeds() <= 0)) {
            continue;
        }
        if (!normBlock.empty() &&
            normalizeText(b.getBlockId()) != normBlock &&
            normalizeText(b.getName()) != normBlock) {
            continue;
        }
        if (!normRoomNo.empty() && normalizeText(r.getRoomNumber()) != normRoomNo) {
            continue;
        }
        if (minCapacity > 0 && r.getCapacity() < minCapacity) {
            continue;
        }
        result.push_back(r);
    }
    return result;
}

bool RoomManager::findRoomForWarden(const std::string& roomId, Room& outRoom) const {
    std::size_t idx = 0;
    if (!roomIdIndex.find(roomId, idx)) {
        return false;
    }
    outRoom = rooms[idx];
    return true;
}

std::string RoomManager::getBlockDisplayName(const std::string& blockId) const {
    return getBlockNameById(blockId);
}

std::vector<RoomTransferRequest> RoomManager::getPendingTransfersFifo() const {
    std::vector<RoomTransferRequest> pending;
    for (const RoomTransferRequest& trf : transfers) {
        if (trf.isPending()) {
            pending.push_back(trf);
        }
    }
    std::sort(pending.begin(), pending.end(),
              [](const RoomTransferRequest& a, const RoomTransferRequest& b) {
                  if (a.getCreatedAt() != b.getCreatedAt()) {
                      return a.getCreatedAt() < b.getCreatedAt();
                  }
                  return RoomTransferRequest::compareIds(a.getTransferId(), b.getTransferId());
              });
    return pending;
}

std::vector<RoomTransferRequest> RoomManager::getAllTransfers() const {
    return transfers;
}

std::vector<RoomAllocation> RoomManager::getAllAllocations() const {
    return allocations;
}

std::vector<RoomAllocation> RoomManager::getRoomAllocationHistory(const std::string& roomId) const {
    std::vector<RoomAllocation> result;
    for (const RoomAllocation& alloc : allocations) {
        if (alloc.getRoomId() == roomId) {
            result.push_back(alloc);
        }
    }
    return result;
}

bool RoomManager::findBlockById(const std::string& blockId, HostelBlock& outBlock) const {
    std::size_t idx = 0;
    if (!blockIdIndex.find(blockId, idx)) {
        return false;
    }
    outBlock = blocks[idx];
    return true;
}

bool RoomManager::isCampusNodeInUse(const std::string& nodeId, std::string& outBlockId) const {
    outBlockId.clear();
    if (nodeId.empty()) {
        return false;
    }
    for (const HostelBlock& b : blocks) {
        if (b.getNodeId() == nodeId) {
            outBlockId = b.getBlockId();
            return true;
        }
    }
    return false;
}
