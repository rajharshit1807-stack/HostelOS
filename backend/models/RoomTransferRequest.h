#ifndef ROOM_TRANSFER_REQUEST_H
#define ROOM_TRANSFER_REQUEST_H

#include <cctype>
#include <ctime>
#include <iostream>
#include <string>

// Represents a student room transfer request (Pending -> Approved / Rejected)
class RoomTransferRequest {
private:
    std::string transferId;
    std::string studentId;
    std::string fromRoomId;
    std::string toRoomId;
    std::string reason;
    std::string status; // Pending, Approved, Rejected
    std::time_t createdAt;
    std::time_t decidedAt;
    std::string decidedBy;
    std::string decisionNote;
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
            return "N/A";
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
    static bool isValidStatus(const std::string& s) {
        return s == "Pending" || s == "Approved" || s == "Rejected";
    }

    // Numeric-aware comparison so TRF-9999 < TRF-10000
    static bool compareIds(const std::string& idA, const std::string& idB) {
        const std::string prefix = "TRF-";
        auto parseNum = [&](const std::string& id, long long& outNum) -> bool {
            if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
                return false;
            }
            long long val = 0;
            for (std::size_t i = prefix.size(); i < id.size(); ++i) {
                unsigned char ch = static_cast<unsigned char>(id[i]);
                if (!std::isdigit(ch) || val > 1000000000000LL) {
                    return false;
                }
                val = val * 10 + (ch - '0');
            }
            outNum = val;
            return true;
        };

        long long a = 0, b = 0;
        if (parseNum(idA, a) && parseNum(idB, b) && a != b) {
            return a < b;
        }
        return idA < idB;
    }

    RoomTransferRequest() : createdAt(0), decidedAt(0), valid(false) {}

    // Constructor for a new Pending transfer request
    RoomTransferRequest(const std::string& transferId,
                        const std::string& studentId,
                        const std::string& fromRoomId,
                        const std::string& toRoomId,
                        const std::string& reason,
                        std::time_t createdAt) {
        if (isBlank(transferId) || isBlank(studentId) || isBlank(fromRoomId) ||
            isBlank(toRoomId) || fromRoomId == toRoomId || isBlank(reason) || createdAt <= 0) {
            this->createdAt = 0;
            this->decidedAt = 0;
            this->valid = false;
            return;
        }
        this->transferId = transferId;
        this->studentId = studentId;
        this->fromRoomId = fromRoomId;
        this->toRoomId = toRoomId;
        this->reason = reason;
        this->status = "Pending";
        this->createdAt = createdAt;
        this->decidedAt = 0;
        this->decidedBy = "";
        this->decisionNote = "";
        this->valid = true;
    }

    // Reconstructs a persisted transfer record from CSV
    static RoomTransferRequest restoreFromRecord(const std::string& transferId,
                                                 const std::string& studentId,
                                                 const std::string& fromRoomId,
                                                 const std::string& toRoomId,
                                                 const std::string& reason,
                                                 const std::string& status,
                                                 std::time_t createdAt,
                                                 std::time_t decidedAt,
                                                 const std::string& decidedBy,
                                                 const std::string& decisionNote) {
        RoomTransferRequest req;
        if (isBlank(transferId) || isBlank(studentId) || isBlank(fromRoomId) ||
            isBlank(toRoomId) || fromRoomId == toRoomId || isBlank(reason) ||
            !isValidStatus(status) || createdAt <= 0) {
            return req;
        }
        if (status == "Pending") {
            if (decidedAt != 0 || !decidedBy.empty() || !decisionNote.empty()) {
                return req;
            }
        } else {
            if (decidedAt < createdAt || isBlank(decidedBy)) {
                return req;
            }
            if (status == "Rejected" && isBlank(decisionNote)) {
                return req;
            }
        }

        req.transferId = transferId;
        req.studentId = studentId;
        req.fromRoomId = fromRoomId;
        req.toRoomId = toRoomId;
        req.reason = reason;
        req.status = status;
        req.createdAt = createdAt;
        req.decidedAt = decidedAt;
        req.decidedBy = decidedBy;
        req.decisionNote = decisionNote;
        req.valid = true;
        return req;
    }

    bool isValid() const { return valid; }
    bool isPending() const { return valid && status == "Pending"; }

    std::string getTransferId() const { return transferId; }
    std::string getStudentId() const { return studentId; }
    std::string getFromRoomId() const { return fromRoomId; }
    std::string getToRoomId() const { return toRoomId; }
    std::string getReason() const { return reason; }
    std::string getStatus() const { return status; }
    std::time_t getCreatedAt() const { return createdAt; }
    std::time_t getDecidedAt() const { return decidedAt; }
    std::string getDecidedBy() const { return decidedBy; }
    std::string getDecisionNote() const { return decisionNote; }

    // Approve transfer (decision note optional)
    bool approve(const std::string& wardenId,
                 const std::string& note,
                 std::time_t decisionTime) {
        if (!valid || status != "Pending" || isBlank(wardenId) ||
            decisionTime <= 0 || decisionTime < createdAt) {
            return false;
        }
        status = "Approved";
        decidedBy = wardenId;
        decisionNote = note;
        decidedAt = decisionTime;
        return true;
    }

    // Reject transfer (mandatory non-blank decision note)
    bool reject(const std::string& wardenId,
                const std::string& note,
                std::time_t decisionTime) {
        if (!valid || status != "Pending" || isBlank(wardenId) ||
            isBlank(note) || decisionTime <= 0 || decisionTime < createdAt) {
            return false;
        }
        status = "Rejected";
        decidedBy = wardenId;
        decisionNote = note;
        decidedAt = decisionTime;
        return true;
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid transfer request record.\n";
            return;
        }
        std::cout << "Transfer ID  : " << transferId
                  << " | Student: " << studentId
                  << " | From: " << fromRoomId
                  << " -> To: " << toRoomId
                  << " | Status: " << status << "\n";
        std::cout << "  Reason     : " << reason
                  << " | Requested: " << formatTimestamp(createdAt) << "\n";
        if (status != "Pending") {
            std::cout << "  Decided By : " << decidedBy
                      << " | At: " << formatTimestamp(decidedAt)
                      << " | Note: " << (decisionNote.empty() ? "(None)" : decisionNote) << "\n";
        }
    }
};

#endif
