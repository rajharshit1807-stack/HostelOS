#ifndef COMPLAINT_EVENT_H
#define COMPLAINT_EVENT_H

#include <ctime>
#include <iostream>
#include <string>

// Represents a single immutable audit event in complaint_history.csv
struct ComplaintEvent {
    std::string eventId;
    std::string complaintId;
    std::string actorId;
    std::string eventType; // CREATED, PRIORITY_ASSIGNED, PRIORITY_OVERRIDE, STATUS_CHANGE, STATUS_UNDO
    std::string oldValue;
    std::string newValue;
    std::string reason;
    std::time_t createdAt = 0;

    static bool isValidEventType(const std::string& type) {
        return type == "CREATED" ||
               type == "PRIORITY_ASSIGNED" ||
               type == "PRIORITY_OVERRIDE" ||
               type == "STATUS_CHANGE" ||
               type == "STATUS_UNDO";
    }

    bool isValid() const {
        return !eventId.empty() &&
               !complaintId.empty() &&
               !actorId.empty() &&
               isValidEventType(eventType) &&
               createdAt > 0;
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

    void display() const {
        std::cout << "[" << eventId << "] " << formatTimestamp(createdAt)
                  << " | " << complaintId
                  << " | Actor: " << actorId
                  << " | " << eventType;
        if (!oldValue.empty() || !newValue.empty()) {
            std::cout << " (" << (oldValue.empty() ? "-" : oldValue)
                      << " -> " << (newValue.empty() ? "-" : newValue) << ")";
        }
        if (!reason.empty()) {
            std::cout << " | Reason: " << reason;
        }
        std::cout << "\n";
    }
};

#endif
