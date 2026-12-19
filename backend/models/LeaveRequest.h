#ifndef LEAVE_REQUEST_H
#define LEAVE_REQUEST_H

#include <cctype>
#include <ctime>
#include <iostream>
#include <string>
#include "storage/CsvUtils.h"
#include "utils/DisplayFormat.h"

// Represents a student leave request strictly matching PRD v2.0 leave_requests.csv:
// leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote
class LeaveRequest {
private:
    std::string leaveId;
    std::string studentId;
    std::time_t departureAt;
    std::time_t returnAt;
    std::string reason;
    std::string status; // Pending, Approved, Rejected, Cancelled
    std::time_t createdAt;
    std::time_t updatedAt;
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

public:
    static bool isValidStatus(const std::string& s) {
        return s == "Pending" || s == "Approved" || s == "Rejected" || s == "Cancelled";
    }

    // Numeric-aware comparison so LV-9999 < LV-10000
    static bool compareIds(const std::string& idA, const std::string& idB) {
        const std::string prefix = "LV-";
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

    static bool compareFifo(const LeaveRequest& a, const LeaveRequest& b) {
        if (a.createdAt != b.createdAt) {
            return a.createdAt < b.createdAt;
        }
        return compareIds(a.leaveId, b.leaveId);
    }

    LeaveRequest()
        : departureAt(0), returnAt(0), createdAt(0), updatedAt(0), decidedAt(0), valid(false) {}

    // Constructor for a new Pending leave request
    LeaveRequest(const std::string& leaveId,
                 const std::string& studentId,
                 std::time_t departureAt,
                 std::time_t returnAt,
                 const std::string& reason,
                 std::time_t createdAt)
        : departureAt(0), returnAt(0), createdAt(0), updatedAt(0), decidedAt(0), valid(false) {
        if (isBlank(leaveId) || isBlank(studentId) || isBlank(reason) ||
            departureAt <= 0 || returnAt <= departureAt || createdAt <= 0) {
            return;
        }
        this->leaveId = leaveId;
        this->studentId = studentId;
        this->departureAt = departureAt;
        this->returnAt = returnAt;
        this->reason = reason;
        this->status = "Pending";
        this->createdAt = createdAt;
        this->updatedAt = createdAt;
        this->decidedAt = 0;
        this->valid = true;
    }

    // Full constructor for reconstructing persisted records from CSV
    LeaveRequest(const std::string& leaveId,
                 const std::string& studentId,
                 std::time_t departureAt,
                 std::time_t returnAt,
                 const std::string& reason,
                 const std::string& status,
                 std::time_t createdAt,
                 std::time_t updatedAt,
                 std::time_t decidedAt,
                 const std::string& decidedBy,
                 const std::string& decisionNote)
        : departureAt(0), returnAt(0), createdAt(0), updatedAt(0), decidedAt(0), valid(false) {
        if (isBlank(leaveId) || isBlank(studentId) || isBlank(reason) ||
            !isValidStatus(status) || departureAt <= 0 || returnAt <= departureAt ||
            createdAt <= 0 || updatedAt < createdAt) {
            return;
        }
        if (status == "Pending") {
            if (decidedAt != 0 || !decidedBy.empty() || !decisionNote.empty()) {
                return;
            }
        } else if (status == "Cancelled") {
            if (decidedAt < createdAt || decidedAt > updatedAt || decidedBy != studentId) {
                return;
            }
        } else {
            // Approved or Rejected
            if (decidedAt < createdAt || decidedAt > updatedAt || isBlank(decidedBy)) {
                return;
            }
            if (status == "Rejected" && isBlank(decisionNote)) {
                return;
            }
        }

        this->leaveId = leaveId;
        this->studentId = studentId;
        this->departureAt = departureAt;
        this->returnAt = returnAt;
        this->reason = reason;
        this->status = status;
        this->createdAt = createdAt;
        this->updatedAt = updatedAt;
        this->decidedAt = decidedAt;
        this->decidedBy = decidedBy;
        this->decisionNote = decisionNote;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getLeaveId() const { return leaveId; }
    std::string getStudentId() const { return studentId; }
    std::time_t getDepartureAt() const { return departureAt; }
    std::time_t getReturnAt() const { return returnAt; }
    std::string getReason() const { return reason; }
    std::string getStatus() const { return status; }
    std::time_t getCreatedAt() const { return createdAt; }
    std::time_t getUpdatedAt() const { return updatedAt; }
    std::time_t getDecidedAt() const { return decidedAt; }
    std::string getDecidedBy() const { return decidedBy; }
    std::string getDecisionNote() const { return decisionNote; }

    bool overlapsInterval(std::time_t otherDepartureAt, std::time_t otherReturnAt) const {
        if (!valid) return false;
        return departureAt < otherReturnAt && otherDepartureAt < returnAt;
    }

    // Approved leave covers a meal iff departureAt <= mealServiceTime < returnAt
    bool coversMealServiceTime(std::time_t mealServiceTime) const {
        if (!valid || status != "Approved" || mealServiceTime <= 0) {
            return false;
        }
        return departureAt <= mealServiceTime && mealServiceTime < returnAt;
    }

    // Scheduled active leave window according to PRD v2.0 (does not assert physical gate exit)
    bool isScheduledActive(std::time_t now) const {
        if (!valid || status != "Approved" || now <= 0) {
            return false;
        }
        return departureAt <= now && now < returnAt;
    }

    // Preserves createdAt and FIFO queue position while updating leave details
    bool editPending(std::time_t newDepartureAt,
                     std::time_t newReturnAt,
                     const std::string& newReason,
                     std::time_t timestamp) {
        if (!valid || status != "Pending" || newDepartureAt <= 0 ||
            newReturnAt <= newDepartureAt || isBlank(newReason) || timestamp < updatedAt) {
            return false;
        }
        departureAt = newDepartureAt;
        returnAt = newReturnAt;
        reason = newReason;
        updatedAt = timestamp;
        return true;
    }

    bool cancel(const std::string& actorStudentId,
                std::time_t timestamp,
                const std::string& note = "Cancelled by student") {
        if (!valid || status != "Pending" || actorStudentId != studentId || timestamp < updatedAt) {
            return false;
        }
        status = "Cancelled";
        decidedAt = timestamp;
        decidedBy = actorStudentId;
        decisionNote = note;
        updatedAt = timestamp;
        return true;
    }

    bool approve(const std::string& wardenId,
                 std::time_t timestamp,
                 const std::string& note = "") {
        if (!valid || status != "Pending" || isBlank(wardenId) || timestamp < updatedAt) {
            return false;
        }
        status = "Approved";
        decidedAt = timestamp;
        decidedBy = wardenId;
        decisionNote = note;
        updatedAt = timestamp;
        return true;
    }

    bool reject(const std::string& wardenId,
                std::time_t timestamp,
                const std::string& note) {
        if (!valid || status != "Pending" || isBlank(wardenId) ||
            timestamp < updatedAt || isBlank(note)) {
            return false;
        }
        status = "Rejected";
        decidedAt = timestamp;
        decidedBy = wardenId;
        decisionNote = note;
        updatedAt = timestamp;
        return true;
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid leave request.\n";
            return;
        }
        std::cout << leaveId << " | Student: " << studentId
                  << " | Status: " << status
                  << " | Departure(IST): " << DisplayFormat::formatDateTimeIST(departureAt)
                  << " | Return(IST): " << DisplayFormat::formatDateTimeIST(returnAt)
                  << " | Reason: " << reason;
        if (decidedAt > 0) {
            std::cout << " | DecidedBy: " << decidedBy
                      << " | At(IST): " << DisplayFormat::formatDateTimeIST(decidedAt);
            if (!decisionNote.empty()) {
                std::cout << " | Note: " << decisionNote;
            }
        }
        std::cout << "\n";
    }
};

#endif
