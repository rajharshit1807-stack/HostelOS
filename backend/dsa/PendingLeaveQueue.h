#ifndef PENDING_LEAVE_QUEUE_H
#define PENDING_LEAVE_QUEUE_H

#include <algorithm>
#include <ctime>
#include <string>
#include <vector>
#include "dsa/ComplaintHashTable.h"
#include "models/LeaveRequest.h"

// Circular-buffer FIFO queue for Pending leave requests ordered by (createdAt, numeric LV- ID).
// Duplicate memberships are rejected in O(1) average time via an internal hash index.
class PendingLeaveQueue {
private:
    struct QueueItem {
        std::string leaveId;
        std::time_t createdAt;
    };

    std::vector<QueueItem> buffer;
    std::size_t head;
    std::size_t tail;
    std::size_t count;
    ComplaintHashTable<bool> memberSet;

    void grow() {
        std::size_t newCap = buffer.empty() ? 8 : buffer.size() * 2;
        std::vector<QueueItem> next(newCap);
        for (std::size_t i = 0; i < count; ++i) {
            next[i] = buffer[(head + i) % buffer.size()];
        }
        buffer.swap(next);
        head = 0;
        tail = count;
    }

    static bool isBefore(const QueueItem& a, const QueueItem& b) {
        if (a.createdAt != b.createdAt) {
            return a.createdAt < b.createdAt;
        }
        return LeaveRequest::compareIds(a.leaveId, b.leaveId);
    }

public:
    PendingLeaveQueue() : head(0), tail(0), count(0), memberSet(32) {}

    bool isEmpty() const { return count == 0; }
    std::size_t size() const { return count; }

    bool contains(const std::string& leaveId) const {
        return memberSet.contains(leaveId);
    }

    // Appends in O(1) amortized time when monotonically newer than current tail;
    // falls back to ordered insertion in O(n log n) worst-case (via std::sort) during out-of-order recovery.
    bool enqueue(const std::string& leaveId, std::time_t createdAt) {
        if (leaveId.empty() || createdAt <= 0 || memberSet.contains(leaveId)) {
            return false;
        }
        if (count == buffer.size()) {
            grow();
        }
        QueueItem item{leaveId, createdAt};
        if (count == 0 || !isBefore(item, buffer[(head + count - 1) % buffer.size()])) {
            buffer[tail] = item;
            tail = (tail + 1) % buffer.size();
            ++count;
        } else {
            // Linearize only when restoring/inserting an older createdAt out of order
            std::vector<QueueItem> ordered;
            ordered.reserve(count + 1);
            for (std::size_t i = 0; i < count; ++i) {
                ordered.push_back(buffer[(head + i) % buffer.size()]);
            }
            ordered.push_back(item);
            std::sort(ordered.begin(), ordered.end(), isBefore);
            for (std::size_t i = 0; i < ordered.size(); ++i) {
                buffer[i] = ordered[i];
            }
            head = 0;
            count = ordered.size();
            tail = count % buffer.size();
        }
        memberSet.upsert(leaveId, true);
        return true;
    }

    bool peekFront(std::string& outLeaveId) const {
        if (count == 0) {
            return false;
        }
        outLeaveId = buffer[head].leaveId;
        return true;
    }

    // O(1) FIFO pop from front
    bool dequeueFront(std::string& outLeaveId) {
        if (count == 0) {
            return false;
        }
        outLeaveId = buffer[head].leaveId;
        head = (head + 1) % buffer.size();
        --count;
        memberSet.remove(outLeaveId);
        return true;
    }

    // O(1) if target is at front, O(n) worst-case if cancelled/reviewed out of front order
    bool removeById(const std::string& leaveId) {
        if (!memberSet.contains(leaveId) || count == 0) {
            return false;
        }
        if (buffer[head].leaveId == leaveId) {
            std::string discarded;
            return dequeueFront(discarded);
        }

        std::vector<QueueItem> remaining;
        remaining.reserve(count - 1);
        for (std::size_t i = 0; i < count; ++i) {
            const QueueItem& item = buffer[(head + i) % buffer.size()];
            if (item.leaveId != leaveId) {
                remaining.push_back(item);
            }
        }
        for (std::size_t i = 0; i < remaining.size(); ++i) {
            buffer[i] = remaining[i];
        }
        head = 0;
        count = remaining.size();
        tail = buffer.empty() ? 0 : (count % buffer.size());
        memberSet.remove(leaveId);
        return true;
    }

    std::vector<std::string> getOrderedIds() const {
        std::vector<std::string> ids;
        ids.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            ids.push_back(buffer[(head + i) % buffer.size()].leaveId);
        }
        return ids;
    }

    void clear() {
        head = 0;
        tail = 0;
        count = 0;
        memberSet.clear();
    }
};

#endif
