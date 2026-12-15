#ifndef UNDO_STACK_H
#define UNDO_STACK_H

#include <ctime>
#include <string>
#include <vector>

// Represents an eligible warden status change that can be safely undone
struct UndoRecord {
    std::string complaintId;
    std::string previousStatus; // e.g., "Pending"
    std::string newStatus;      // e.g., "In Progress"
    std::string actorId;
    std::time_t actionTimestamp = 0;
};

/*
 * Educational Stack (LIFO) for eligible complaint status undo operations.
 * Time Complexities:
 *   - push() / pop() / peek() / isEmpty(): O(1)
 *   - invalidateComplaint(): O(n) to clear superseded entries when conflicting changes occur
 */
class UndoStack {
private:
    std::vector<UndoRecord> stack;

public:
    bool isEmpty() const {
        return stack.empty();
    }

    std::size_t size() const {
        return stack.size();
    }

    void clear() {
        stack.clear();
    }

    void push(const UndoRecord& record) {
        stack.push_back(record);
    }

    bool peek(UndoRecord& outRecord) const {
        if (stack.empty()) {
            return false;
        }
        outRecord = stack.back();
        return true;
    }

    bool pop(UndoRecord& outRecord) {
        if (stack.empty()) {
            return false;
        }
        outRecord = stack.back();
        stack.pop_back();
        return true;
    }

    // Removes earlier undo entries for a complaint if a later conflicting change happens
    void invalidateComplaint(const std::string& complaintId) {
        std::vector<UndoRecord> filtered;
        filtered.reserve(stack.size());
        for (const auto& rec : stack) {
            if (rec.complaintId != complaintId) {
                filtered.push_back(rec);
            }
        }
        stack.swap(filtered);
    }
};

#endif
