#ifndef ROOM_H
#define ROOM_H

#include <cctype>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

// Student-safe public view of a room (hides private occupant student IDs per PRD ROOM-02)
struct RoomAvailabilityView {
    std::string roomId;
    std::string blockId;
    std::string blockName;
    std::string roomNumber;
    int capacity = 0;
    int occupiedCount = 0;
    int availableBeds = 0;
    bool active = false;

    void display() const {
        std::cout << "Room ID: " << roomId
                  << " | Block: " << blockName << " (" << blockId << ")"
                  << " | Room No: " << roomNumber
                  << " | Capacity: " << capacity
                  << " | Occupied: " << occupiedCount
                  << " | Available: " << availableBeds
                  << " | Status: " << (active ? "Active" : "Inactive") << "\n";
    }
};

// Represents a hostel room with dynamic capacity and dynamic occupant tracking.
// Occupants are reconstructed from active room_allocations.csv records on startup.
class Room {
private:
    std::string roomId;
    std::string blockId;
    std::string roomNumber;
    int capacity;
    bool active;
    bool valid;
    std::vector<std::string> occupantIds;

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

public:
    static constexpr int MIN_CAPACITY = 1;
    static constexpr int MAX_CAPACITY = 6;

    static bool isValidCapacity(int cap) {
        return cap >= MIN_CAPACITY && cap <= MAX_CAPACITY;
    }

    Room() : capacity(0), active(false), valid(false) {}

    Room(const std::string& roomId,
         const std::string& blockId,
         const std::string& roomNumber,
         int capacity,
         bool active = true) {
        if (isBlank(roomId) || isBlank(blockId) || isBlank(roomNumber) || !isValidCapacity(capacity)) {
            this->roomId = "";
            this->blockId = "";
            this->roomNumber = "";
            this->capacity = 0;
            this->active = false;
            this->valid = false;
            return;
        }
        this->roomId = roomId;
        this->blockId = blockId;
        this->roomNumber = roomNumber;
        this->capacity = capacity;
        this->active = active;
        this->valid = true;
    }

    // Preserves previously persisted historical rooms (any positive capacity) without silent deletion
    static Room fromStorage(const std::string& roomId,
                            const std::string& blockId,
                            const std::string& roomNumber,
                            int capacity,
                            bool active) {
        Room r;
        if (isBlank(roomId) || isBlank(blockId) || isBlank(roomNumber) || capacity <= 0) {
            return r;
        }
        r.roomId = roomId;
        r.blockId = blockId;
        r.roomNumber = roomNumber;
        r.capacity = capacity;
        r.active = active;
        r.valid = true;
        return r;
    }

    bool isValid() const { return valid; }
    std::string getRoomId() const { return roomId; }
    std::string getBlockId() const { return blockId; }
    std::string getRoomNumber() const { return roomNumber; }
    int getCapacity() const { return capacity; }
    bool isActive() const { return active; }

    int getOccupiedCount() const {
        return static_cast<int>(occupantIds.size());
    }

    int getAvailableBeds() const {
        int avail = capacity - getOccupiedCount();
        return avail > 0 ? avail : 0;
    }

    bool isFull() const {
        return getOccupiedCount() >= capacity;
    }

    const std::vector<std::string>& getOccupantIds() const {
        return occupantIds;
    }

    bool hasOccupant(const std::string& studentId) const {
        for (const std::string& id : occupantIds) {
            if (id == studentId) {
                return true;
            }
        }
        return false;
    }

    void clearOccupants() {
        occupantIds.clear();
    }

    // Time Complexity: O(k) where k is current occupancy, due to hasOccupant() linear
    // duplicate search (the underlying std::vector::push_back itself is amortized O(1)).
    bool addOccupant(const std::string& studentId) {
        if (!valid || !active || isBlank(studentId) || isFull() || hasOccupant(studentId)) {
            return false;
        }
        occupantIds.push_back(studentId);
        return true;
    }

    // Used when reconstructing occupancy from persisted allocations; O(k) due to duplicate check.
    bool restoreOccupant(const std::string& studentId) {
        if (!valid || isBlank(studentId) || isFull() || hasOccupant(studentId)) {
            return false;
        }
        occupantIds.push_back(studentId);
        return true;
    }

    bool removeOccupant(const std::string& studentId) {
        for (std::size_t i = 0; i < occupantIds.size(); ++i) {
            if (occupantIds[i] == studentId) {
                occupantIds.erase(occupantIds.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        return false;
    }

    // Cannot reduce capacity below current occupancy (PRD ROOM-05) or exceed 1-6 beds
    bool setCapacity(int newCapacity) {
        if (!valid || !isValidCapacity(newCapacity) || newCapacity < getOccupiedCount()) {
            return false;
        }
        capacity = newCapacity;
        return true;
    }

    bool setRoomNumber(const std::string& newRoomNumber) {
        if (!valid || isBlank(newRoomNumber)) {
            return false;
        }
        roomNumber = newRoomNumber;
        return true;
    }

    // Cannot deactivate an occupied room (PRD ROOM-05)
    bool setActive(bool isActiveFlag) {
        if (!valid) {
            return false;
        }
        if (!isActiveFlag && getOccupiedCount() > 0) {
            return false;
        }
        active = isActiveFlag;
        return true;
    }

    RoomAvailabilityView toPublicView(const std::string& blockName) const {
        return RoomAvailabilityView{
            roomId,
            blockId,
            blockName,
            roomNumber,
            capacity,
            getOccupiedCount(),
            getAvailableBeds(),
            active
        };
    }

    void displayForWarden(const std::string& blockName) const {
        if (!valid) {
            std::cout << "Invalid room record.\n";
            return;
        }
        toPublicView(blockName).display();
        std::cout << "  Occupants (" << occupantIds.size() << "): ";
        if (occupantIds.empty()) {
            std::cout << "None";
        } else {
            for (std::size_t i = 0; i < occupantIds.size(); ++i) {
                if (i > 0) std::cout << ", ";
                std::cout << occupantIds[i];
            }
        }
        std::cout << "\n";
    }
};

#endif
