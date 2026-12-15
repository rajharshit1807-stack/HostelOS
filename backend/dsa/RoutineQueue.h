#ifndef ROUTINE_QUEUE_H
#define ROUTINE_QUEUE_H

#include <cstddef>
#include <ctime>
#include <string>
#include <unordered_set>
#include <vector>
#include "Complaint.h"

// Entry stored in the FIFO Queue for routine (P4) pending complaints
struct QueueEntry {
    std::string complaintId;
    std::time_t createdAt;
};

/*
 * Educational Circular-Buffer FIFO Queue for routine P4 complaints.
 * Uses an active ID hash set alongside the circular buffer so duplicate checks
 * are O(1) average and removal / ordered insertion run in single-pass O(n).
 * Time Complexities:
 *   - contains(): O(1) average
 *   - enqueue(): O(1) amortized
 *   - dequeue() / peek(): O(1)
 *   - remove() / enqueueBySubmissionOrder(): O(n) single linear pass
 */
class RoutineQueue {
private:
    std::vector<QueueEntry> buffer;
    std::unordered_set<std::string> activeIds;
    std::size_t head;
    std::size_t count;

    void grow() {
        std::size_t oldCap = buffer.size();
        std::size_t newCap = oldCap == 0 ? 16 : oldCap * 2;
        std::vector<QueueEntry> newBuffer(newCap);
        for (std::size_t i = 0; i < count; ++i) {
            newBuffer[i] = buffer[(head + i) % oldCap];
        }
        buffer.swap(newBuffer);
        head = 0;
    }

public:
    explicit RoutineQueue(std::size_t initialCapacity = 16)
        : buffer(initialCapacity > 0 ? initialCapacity : 16), head(0), count(0) {}

    bool isEmpty() const {
        return count == 0;
    }

    std::size_t size() const {
        return count;
    }

    void clear() {
        head = 0;
        count = 0;
        activeIds.clear();
    }

    bool contains(const std::string& complaintId) const {
        return activeIds.find(complaintId) != activeIds.end();
    }

    // Standard FIFO enqueue at tail in O(1) amortized time; rejects duplicates
    bool enqueue(const std::string& complaintId, std::time_t createdAt) {
        if (contains(complaintId)) {
            return false;
        }
        if (count == buffer.size()) {
            grow();
        }
        std::size_t tail = (head + count) % buffer.size();
        buffer[tail] = QueueEntry{complaintId, createdAt};
        activeIds.insert(complaintId);
        ++count;
        return true;
    }

    // Inserts in O(n) preserving (createdAt, numeric complaintId) order
    bool enqueueBySubmissionOrder(const std::string& complaintId, std::time_t createdAt) {
        if (contains(complaintId)) {
            return false;
        }
        std::size_t oldCap = buffer.size();
        std::size_t newCap = (count + 1 > oldCap) ? (oldCap == 0 ? 16 : oldCap * 2) : oldCap;
        std::vector<QueueEntry> newBuffer(newCap);

        bool inserted = false;
        std::size_t outIdx = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const QueueEntry& cur = buffer[(head + i) % oldCap];
            if (!inserted &&
                (createdAt < cur.createdAt ||
                 (createdAt == cur.createdAt && Complaint::compareIds(complaintId, cur.complaintId)))) {
                newBuffer[outIdx++] = QueueEntry{complaintId, createdAt};
                inserted = true;
            }
            newBuffer[outIdx++] = cur;
        }
        if (!inserted) {
            newBuffer[outIdx++] = QueueEntry{complaintId, createdAt};
        }

        buffer.swap(newBuffer);
        head = 0;
        count = outIdx;
        activeIds.insert(complaintId);
        return true;
    }

    bool peek(QueueEntry& outEntry) const {
        if (count == 0) {
            return false;
        }
        outEntry = buffer[head];
        return true;
    }

    bool dequeue(QueueEntry& outEntry) {
        if (count == 0) {
            return false;
        }
        outEntry = buffer[head];
        activeIds.erase(outEntry.complaintId);
        head = (head + 1) % buffer.size();
        --count;
        return true;
    }

    // Single-pass O(n) removal preserving relative FIFO order of remaining entries
    bool remove(const std::string& complaintId) {
        if (!contains(complaintId)) {
            return false;
        }
        std::size_t cap = buffer.size();
        std::vector<QueueEntry> newBuffer(cap);
        std::size_t outIdx = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const QueueEntry& cur = buffer[(head + i) % cap];
            if (cur.complaintId != complaintId) {
                newBuffer[outIdx++] = cur;
            }
        }
        buffer.swap(newBuffer);
        head = 0;
        count = outIdx;
        activeIds.erase(complaintId);
        return true;
    }

    // Returns a FIFO-ordered snapshot without altering the queue
    std::vector<QueueEntry> getAllEntries() const {
        std::vector<QueueEntry> result;
        result.reserve(count);
        std::size_t cap = buffer.size();
        for (std::size_t i = 0; i < count; ++i) {
            result.push_back(buffer[(head + i) % cap]);
        }
        return result;
    }
};

#endif
