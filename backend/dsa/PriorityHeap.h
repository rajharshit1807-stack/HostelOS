#ifndef PRIORITY_HEAP_H
#define PRIORITY_HEAP_H

#include <ctime>
#include <string>
#include <utility>
#include <vector>
#include "Complaint.h"

// Entry stored in the Binary Min-Heap for active priority processing (P1-P3)
struct HeapEntry {
    std::string complaintId;
    int priorityRank;       // 1 = P1 (highest), 2 = P2, 3 = P3, 4 = P4
    std::time_t createdAt;  // Earlier submission wins ties (FCFS)
};

/*
 * Educational Binary Min-Heap for prioritizing pending complaints.
 * Time Complexities:
 *   - peek(): O(1)
 *   - pop(): O(log n)
 *   - push() (with duplicate check): O(n) to check duplicates + O(log n) sift
 *   - remove() / updatePriority(): O(n) to locate ID + O(log n) sift
 *   - getOrderedEntries(): O(n log n) on a copy (does not mutate the heap)
 */
class PriorityHeap {
private:
    std::vector<HeapEntry> heap;

    // Returns true if entry 'a' must appear before entry 'b'
    static bool hasHigherPriority(const HeapEntry& a, const HeapEntry& b) {
        if (a.priorityRank != b.priorityRank) {
            return a.priorityRank < b.priorityRank;
        }
        if (a.createdAt != b.createdAt) {
            return a.createdAt < b.createdAt;
        }
        return Complaint::compareIds(a.complaintId, b.complaintId);
    }

    int findIndex(const std::string& complaintId) const {
        for (std::size_t i = 0; i < heap.size(); ++i) {
            if (heap[i].complaintId == complaintId) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    // Returns true if the element moved upward
    bool siftUp(std::size_t index) {
        bool moved = false;
        while (index > 0) {
            std::size_t parent = (index - 1) / 2;
            if (hasHigherPriority(heap[index], heap[parent])) {
                std::swap(heap[index], heap[parent]);
                index = parent;
                moved = true;
            } else {
                break;
            }
        }
        return moved;
    }

    void siftDown(std::size_t index) {
        std::size_t n = heap.size();
        while (true) {
            std::size_t left = 2 * index + 1;
            std::size_t right = 2 * index + 2;
            std::size_t best = index;

            if (left < n && hasHigherPriority(heap[left], heap[best])) {
                best = left;
            }
            if (right < n && hasHigherPriority(heap[right], heap[best])) {
                best = right;
            }

            if (best != index) {
                std::swap(heap[index], heap[best]);
                index = best;
            } else {
                break;
            }
        }
    }

    void restoreHeapAt(std::size_t index) {
        if (index >= heap.size()) {
            return;
        }
        if (!siftUp(index)) {
            siftDown(index);
        }
    }

public:
    bool isEmpty() const {
        return heap.empty();
    }

    std::size_t size() const {
        return heap.size();
    }

    bool contains(const std::string& complaintId) const {
        return findIndex(complaintId) != -1;
    }

    void clear() {
        heap.clear();
    }

    // Verifies the min-heap invariant across all parent-child pairs (useful for tests/audits)
    bool isValidHeap() const {
        for (std::size_t i = 0; i < heap.size(); ++i) {
            std::size_t left = 2 * i + 1;
            std::size_t right = 2 * i + 2;
            if (left < heap.size() && hasHigherPriority(heap[left], heap[i])) {
                return false;
            }
            if (right < heap.size() && hasHigherPriority(heap[right], heap[i])) {
                return false;
            }
        }
        return true;
    }

    // Inserts a new entry, or updates existing entry in place to prevent duplicates/stale items
    void push(const std::string& complaintId, int priorityRank, std::time_t createdAt) {
        int existingIdx = findIndex(complaintId);
        if (existingIdx != -1) {
            heap[existingIdx].priorityRank = priorityRank;
            heap[existingIdx].createdAt = createdAt;
            restoreHeapAt(static_cast<std::size_t>(existingIdx));
            return;
        }

        heap.push_back(HeapEntry{complaintId, priorityRank, createdAt});
        siftUp(heap.size() - 1);
    }

    bool peek(HeapEntry& outEntry) const {
        if (heap.empty()) {
            return false;
        }
        outEntry = heap[0];
        return true;
    }

    bool pop(HeapEntry& outEntry) {
        if (heap.empty()) {
            return false;
        }
        outEntry = heap[0];
        heap[0] = heap.back();
        heap.pop_back();
        if (!heap.empty()) {
            siftDown(0);
        }
        return true;
    }

    bool updatePriority(const std::string& complaintId, int newPriorityRank) {
        int idx = findIndex(complaintId);
        if (idx == -1) {
            return false;
        }
        heap[idx].priorityRank = newPriorityRank;
        restoreHeapAt(static_cast<std::size_t>(idx));
        return true;
    }

    bool remove(const std::string& complaintId) {
        int idx = findIndex(complaintId);
        if (idx == -1) {
            return false;
        }
        std::size_t pos = static_cast<std::size_t>(idx);
        if (pos == heap.size() - 1) {
            heap.pop_back();
            return true;
        }
        heap[pos] = heap.back();
        heap.pop_back();
        restoreHeapAt(pos);
        return true;
    }

    // Returns a sorted copy without losing or mutating records in the live heap
    std::vector<HeapEntry> getOrderedEntries() const {
        PriorityHeap copyHeap = *this;
        std::vector<HeapEntry> ordered;
        ordered.reserve(copyHeap.size());
        HeapEntry entry;
        while (copyHeap.pop(entry)) {
            ordered.push_back(entry);
        }
        return ordered;
    }
};

#endif
