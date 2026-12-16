#ifndef ROOM_REPOSITORY_H
#define ROOM_REPOSITORY_H

#include <string>
#include <utility>
#include <vector>
#include "models/HostelBlock.h"
#include "models/Room.h"
#include "models/RoomAllocation.h"
#include "models/RoomTransferRequest.h"

// Centralized CSV repository for hostel_blocks.csv, rooms.csv,
// room_allocations.csv, room_transfers.csv, and room ID counters in settings.csv.
class RoomRepository {
private:
    std::string dataDir;
    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    std::string blocksPath() const;
    std::string roomsPath() const;
    std::string allocationsPath() const;
    std::string transfersPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    static std::string serializeBlocks(const std::vector<HostelBlock>& blocks);
    static std::string serializeRooms(const std::vector<Room>& rooms);
    static std::string serializeAllocations(const std::vector<RoomAllocation>& allocations);
    static std::string serializeTransfers(const std::vector<RoomTransferRequest>& transfers);
    static std::string serializeSettings(
        int nextBlockNum,
        int nextRoomNum,
        int nextAllocationNum,
        int nextTransferNum,
        const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool readExtraSettingsFromDisk(
        std::vector<std::pair<std::string, std::string>>& outExtra,
        std::string& errorMessage) const;

    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    explicit RoomRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    bool initializeMissingFiles(std::string& errorMessage) const;

    bool loadAll(std::vector<HostelBlock>& outBlocks,
                 std::vector<Room>& outRooms,
                 std::vector<RoomAllocation>& outAllocations,
                 std::vector<RoomTransferRequest>& outTransfers,
                 int& outNextBlockNum,
                 int& outNextRoomNum,
                 int& outNextAllocationNum,
                 int& outNextTransferNum,
                 std::string& errorMessage) const;

    bool saveAll(const std::vector<HostelBlock>& blocks,
                 const std::vector<Room>& rooms,
                 const std::vector<RoomAllocation>& allocations,
                 const std::vector<RoomTransferRequest>& transfers,
                 int nextBlockNum,
                 int nextRoomNum,
                 int nextAllocationNum,
                 int nextTransferNum,
                 std::string& errorMessage) const;
};

#endif
