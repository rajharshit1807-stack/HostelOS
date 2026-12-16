#ifndef ROOM_ALLOCATION_H
#define ROOM_ALLOCATION_H

#include <cctype>
#include <ctime>
#include <iostream>
#include <string>

// Represents a student's room allocation record (active when endAt == 0)
class RoomAllocation {
private:
    std::string allocationId;
    std::string studentId;
    std::string roomId;
    std::time_t startAt;
    std::time_t endAt; // 0 means currently active
    bool valid;

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

    static std::string formatTimestamp(std::time_t ts) {
        if (ts <= 0) {
            return "Active (Present)";
        }
        std::tm* info = std::localtime(&ts);
        if (info == nullptr) {
            return "N/A";
        }
        char buf[32];
        if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", info) == 0) {
            return "N/A";
        }
        return std::string(buf);
    }

public:
    RoomAllocation() : startAt(0), endAt(0), valid(false) {}

    RoomAllocation(const std::string& allocationId,
                   const std::string& studentId,
                   const std::string& roomId,
                   std::time_t startAt,
                   std::time_t endAt = 0) {
        if (isBlank(allocationId) || isBlank(studentId) || isBlank(roomId) || startAt <= 0) {
            this->startAt = 0;
            this->endAt = 0;
            this->valid = false;
            return;
        }
        if (endAt != 0 && endAt < startAt) {
            this->startAt = 0;
            this->endAt = 0;
            this->valid = false;
            return;
        }
        this->allocationId = allocationId;
        this->studentId = studentId;
        this->roomId = roomId;
        this->startAt = startAt;
        this->endAt = endAt;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    bool isActive() const { return valid && endAt == 0; }

    std::string getAllocationId() const { return allocationId; }
    std::string getStudentId() const { return studentId; }
    std::string getRoomId() const { return roomId; }
    std::time_t getStartAt() const { return startAt; }
    std::time_t getEndAt() const { return endAt; }

    bool terminate(std::time_t endedAt) {
        if (!valid || endAt != 0 || endedAt <= 0 || endedAt < startAt) {
            return false;
        }
        endAt = endedAt;
        return true;
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid allocation record.\n";
            return;
        }
        std::cout << "Allocation ID: " << allocationId
                  << " | Student: " << studentId
                  << " | Room: " << roomId
                  << " | Start: " << formatTimestamp(startAt)
                  << " | End: " << formatTimestamp(endAt) << "\n";
    }
};

#endif
