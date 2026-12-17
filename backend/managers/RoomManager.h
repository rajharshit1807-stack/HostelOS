#ifndef ROOM_MANAGER_H
#define ROOM_MANAGER_H

#include <ctime>
#include <string>
#include <unordered_set>
#include <vector>
#include "models/HostelBlock.h"
#include "models/Room.h"
#include "models/RoomAllocation.h"
#include "models/RoomTransferRequest.h"
#include "dsa/ComplaintHashTable.h"
#include "storage/RoomRepository.h"

/*
 * Central service layer managing hostel blocks, rooms with dynamic capacities,
 * student allocations, transfer requests, allocation/transfer history, and CSV persistence.
 * Enforces student privacy (no occupant IDs exposed to students) and ownership isolation.
 */
class RoomManager {
private:
    std::vector<HostelBlock> blocks;
    std::vector<Room> rooms;
    std::vector<RoomAllocation> allocations;
    std::vector<RoomTransferRequest> transfers;

    ComplaintHashTable<std::size_t> blockIdIndex;
    ComplaintHashTable<std::size_t> blockNameIndex;
    ComplaintHashTable<std::size_t> roomIdIndex;
    ComplaintHashTable<std::size_t> blockRoomCompositeIndex;
    ComplaintHashTable<std::size_t> allocationIdIndex;
    ComplaintHashTable<std::size_t> activeStudentAllocationIndex;
    ComplaintHashTable<std::size_t> transferIdIndex;

    std::unordered_set<std::string> knownStudentIds;
    std::unordered_set<std::string> knownWardenIds;

    RoomRepository repository;
    int nextBlockNum;
    int nextRoomNum;
    int nextAllocationNum;
    int nextTransferNum;
    bool initialized;

    static bool isBlank(const std::string& text);
    static std::string normalizeText(const std::string& text);
    static std::string makeBlockRoomKey(const std::string& blockId, const std::string& roomNumber);

    std::string generateBlockId();
    std::string generateRoomId();
    std::string generateAllocationId();
    std::string generateTransferId();

    bool rebuildIndices(std::string& errorMessage);
    bool hasPendingTransferForRoom(const std::string& roomId) const;
    std::string getBlockNameById(const std::string& blockId) const;

    bool saveStateWithRollback(const std::vector<HostelBlock>& prevBlocks,
                               const std::vector<Room>& prevRooms,
                               const std::vector<RoomAllocation>& prevAllocations,
                               const std::vector<RoomTransferRequest>& prevTransfers,
                               int prevNextBlk,
                               int prevNextRm,
                               int prevNextAlloc,
                               int prevNextTrf,
                               std::string& errorMessage);

public:
    explicit RoomManager(const std::string& dataDir = "data");

    bool initialize(std::string& errorMessage);
    bool isInitialized() const;

    // Known demo/registered user management
    void registerKnownStudent(const std::string& studentId);
    void registerKnownWarden(const std::string& wardenId);
    bool isKnownStudent(const std::string& studentId) const;
    bool isKnownWarden(const std::string& wardenId) const;

    // Fault-injection hooks for repository testing
    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    // Summary counts
    std::size_t totalBlocks() const;
    std::size_t totalRooms() const;
    std::size_t totalAllocations() const;
    std::size_t totalTransfers() const;
    int getTotalActiveCapacity() const;
    int getTotalOccupiedBeds() const;
    int getTotalAvailableBeds() const;

    // Block & Room management (Warden)
    bool createBlock(const std::string& wardenId,
                     const std::string& blockName,
                     std::string& outBlockId,
                     std::string& errorMessage);

    bool setBlockActive(const std::string& wardenId,
                        const std::string& blockId,
                        bool active,
                        std::string& errorMessage);

    bool setBlockNodeId(const std::string& wardenId,
                        const std::string& blockId,
                        const std::string& nodeId,
                        std::string& errorMessage);

    bool createRoom(const std::string& wardenId,
                    const std::string& blockId,
                    const std::string& roomNumber,
                    int capacity,
                    std::string& outRoomId,
                    std::string& errorMessage);

    bool updateRoomCapacity(const std::string& wardenId,
                            const std::string& roomId,
                            int newCapacity,
                            std::string& errorMessage);

    bool updateRoomNumber(const std::string& wardenId,
                          const std::string& roomId,
                          const std::string& newRoomNumber,
                          std::string& errorMessage);

    bool setRoomActive(const std::string& wardenId,
                       const std::string& roomId,
                       bool active,
                       std::string& errorMessage);

    // Allocation & Vacate (Warden)
    bool allocateStudent(const std::string& wardenId,
                         const std::string& studentId,
                         const std::string& roomId,
                         std::string& outAllocationId,
                         std::string& errorMessage,
                         std::time_t now = std::time(nullptr));

    bool removeStudentFromRoom(const std::string& wardenId,
                               const std::string& studentId,
                               std::string& errorMessage,
                               std::time_t now = std::time(nullptr));

    // Transfer workflow
    bool requestTransfer(const std::string& studentId,
                         const std::string& toRoomId,
                         const std::string& reason,
                         std::string& outTransferId,
                         std::string& errorMessage,
                         std::time_t now = std::time(nullptr));

    bool decideTransfer(const std::string& wardenId,
                        const std::string& transferId,
                        bool approve,
                        const std::string& decisionNote,
                        std::string& errorMessage,
                        std::time_t now = std::time(nullptr));

    // Student-facing queries (privacy-safe & ownership-checked)
    std::vector<RoomAvailabilityView> getPublicRooms(bool onlyAvailable = false,
                                                     const std::string& blockFilter = "",
                                                     const std::string& roomNumberFilter = "",
                                                     int minCapacity = 0) const;

    bool hasActiveAllocation(const std::string& studentId) const;

    bool getStudentActiveRoomDisplay(const std::string& studentId,
                                     std::string& outRoomDisplay,
                                     std::string& outRoomId) const;

    bool getStudentActiveAllocation(const std::string& requestingStudentId,
                                    const std::string& targetStudentId,
                                    RoomAllocation& outAllocation,
                                    std::string& errorMessage) const;

    bool getStudentAllocationHistory(const std::string& requestingStudentId,
                                     const std::string& targetStudentId,
                                     std::vector<RoomAllocation>& outAllocations,
                                     std::string& errorMessage) const;

    bool getStudentTransferHistory(const std::string& requestingStudentId,
                                   const std::string& targetStudentId,
                                   std::vector<RoomTransferRequest>& outTransfers,
                                   std::string& errorMessage) const;

    // Warden-facing queries
    std::vector<HostelBlock> getAllBlocks() const;
    bool findBlockById(const std::string& blockId, HostelBlock& outBlock) const;
    bool isCampusNodeInUse(const std::string& nodeId, std::string& outBlockId) const;
    std::vector<Room> getAllRoomsForWarden(bool onlyAvailable = false,
                                           const std::string& blockFilter = "",
                                           const std::string& roomNumberFilter = "",
                                           int minCapacity = 0) const;
    bool findRoomForWarden(const std::string& roomId, Room& outRoom) const;
    std::string getBlockDisplayName(const std::string& blockId) const;
    std::vector<RoomTransferRequest> getPendingTransfersFifo() const;
    std::vector<RoomTransferRequest> getAllTransfers() const;
    std::vector<RoomAllocation> getAllAllocations() const;
    std::vector<RoomAllocation> getRoomAllocationHistory(const std::string& roomId) const;
};

#endif
