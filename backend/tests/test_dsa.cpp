#include <cassert>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
#include "dsa/PriorityHeap.h"
#include "dsa/ComplaintHashTable.h"
#include "dsa/RoutineQueue.h"
#include "dsa/UndoStack.h"

int main() {
    const std::time_t t0 = 1765800000;

    // 1. Binary Min-Heap tests
    PriorityHeap heap;
    assert(heap.isEmpty());
    HeapEntry out;
    assert(!heap.peek(out));
    assert(!heap.pop(out));

    // Insert mixed priorities and equal-priority timestamps (FCFS + ID tie-breaker)
    heap.push("CMP-1003", 3, t0 + 10);
    heap.push("CMP-1002", 1, t0 + 50);
    heap.push("CMP-1001", 1, t0 + 20);
    heap.push("CMP-1004", 2, t0 + 5);
    heap.push("CMP-1005", 1, t0 + 20); // Equal priority and timestamp to CMP-1001 -> ID breaks tie

    assert(heap.size() == 5);

    // Prevent duplicate entries: pushing CMP-1003 again updates rank instead of duplicating
    heap.push("CMP-1003", 2, t0 + 10);
    assert(heap.size() == 5);

    // Update priority: raise CMP-1004 from P2 to P1 (earliest timestamp t0 + 5 -> becomes root)
    assert(heap.updatePriority("CMP-1004", 1));
    assert(heap.peek(out) && out.complaintId == "CMP-1004");

    // Non-mutating ordered copy check
    std::vector<HeapEntry> ordered = heap.getOrderedEntries();
    assert(ordered.size() == 5);
    assert(ordered[0].complaintId == "CMP-1004"); // P1, t0+5
    assert(ordered[1].complaintId == "CMP-1001"); // P1, t0+20, ID CMP-1001
    assert(ordered[2].complaintId == "CMP-1005"); // P1, t0+20, ID CMP-1005
    assert(ordered[3].complaintId == "CMP-1002"); // P1, t0+50
    assert(ordered[4].complaintId == "CMP-1003"); // P2, t0+10
    assert(heap.size() == 5); // Heap not emptied by getOrderedEntries()

    // Remove resolved complaint from active heap
    assert(heap.remove("CMP-1001"));
    assert(!heap.contains("CMP-1001"));
    assert(!heap.remove("CMP-9999"));
    assert(heap.size() == 4);

    // 2. Hash Table tests (collision handling + dynamic resizing + duplicate rejection)
    ComplaintHashTable<std::size_t> table(4); // Small bucket count to force collisions & rehashing
    std::size_t initialBuckets = table.bucketCount();
    assert(initialBuckets == 4);

    for (std::size_t i = 0; i < 30; ++i) {
        std::string key = "CMP-" + std::to_string(1001 + i);
        assert(table.insert(key, i));
    }
    assert(table.size() == 30);
    assert(table.bucketCount() > initialBuckets); // Dynamic resize occurred
    assert(table.loadFactor() <= 0.75);

    // Duplicate insertion rejected
    assert(!table.insert("CMP-1001", 999));
    std::size_t foundVal = 0;
    assert(table.find("CMP-1001", foundVal) && foundVal == 0);
    assert(table.find("CMP-1030", foundVal) && foundVal == 29);
    assert(!table.find("CMP-9999", foundVal));

    // Collision stress: keys with same sum/pattern and removal
    table.upsert("CMP-1001", 555);
    assert(table.find("CMP-1001", foundVal) && foundVal == 555);
    assert(table.remove("CMP-1015"));
    assert(!table.contains("CMP-1015"));
    assert(table.size() == 29);

    // 3. FIFO Routine Queue tests (including circular wrap-around and grow)
    RoutineQueue rq(4);
    assert(rq.isEmpty());
    assert(rq.enqueue("CMP-2001", t0 + 10));
    assert(rq.enqueue("CMP-2002", t0 + 20));
    assert(rq.enqueue("CMP-2003", t0 + 30));
    assert(!rq.enqueue("CMP-2002", t0 + 20)); // Duplicate rejected

    QueueEntry qOut;
    assert(rq.dequeue(qOut) && qOut.complaintId == "CMP-2001"); // Advances head
    assert(rq.enqueue("CMP-2004", t0 + 40)); // Wraps around
    assert(rq.enqueue("CMP-2005", t0 + 50)); // Triggers grow while wrapped
    assert(rq.enqueue("CMP-2006", t0 + 60));
    assert(rq.size() == 5);

    // Remove middle item (e.g., upgraded to P2 or resolved) while preserving FIFO order
    assert(rq.remove("CMP-2004"));
    assert(!rq.contains("CMP-2004"));
    std::vector<QueueEntry> snap = rq.getAllEntries();
    assert(snap.size() == 4);
    assert(snap[0].complaintId == "CMP-2002");
    assert(snap[1].complaintId == "CMP-2003");
    assert(snap[2].complaintId == "CMP-2005");
    assert(snap[3].complaintId == "CMP-2006");

    // 4. Undo Stack tests
    UndoStack undoStack;
    assert(undoStack.isEmpty());
    undoStack.push(UndoRecord{"CMP-1001", "Pending", "In Progress", "WRD-01", t0 + 100});
    undoStack.push(UndoRecord{"CMP-1002", "Pending", "In Progress", "WRD-01", t0 + 200});
    assert(undoStack.size() == 2);

    UndoRecord top;
    assert(undoStack.peek(top) && top.complaintId == "CMP-1002");
    undoStack.invalidateComplaint("CMP-1002"); // Conflicting later change invalidates CMP-1002
    assert(undoStack.size() == 1);
    assert(undoStack.pop(top) && top.complaintId == "CMP-1001");
    assert(undoStack.isEmpty());

    // 5. Regression: Numeric ID tie-breaking beyond CMP-9999 & heap invariant after arbitrary ops
    PriorityHeap bigIdHeap;
    bigIdHeap.push("CMP-10001", 2, t0);
    bigIdHeap.push("CMP-9999", 2, t0);
    bigIdHeap.push("CMP-10000", 2, t0);
    bigIdHeap.push("CMP-9998", 2, t0);
    assert(bigIdHeap.isValidHeap());

    std::vector<HeapEntry> bigOrdered = bigIdHeap.getOrderedEntries();
    assert(bigOrdered[0].complaintId == "CMP-9998");
    assert(bigOrdered[1].complaintId == "CMP-9999");
    assert(bigOrdered[2].complaintId == "CMP-10000");
    assert(bigOrdered[3].complaintId == "CMP-10001");

    // Arbitrary priority upgrades, downgrades, and middle/root removals maintain heap invariant
    assert(bigIdHeap.updatePriority("CMP-10001", 1));
    assert(bigIdHeap.isValidHeap());
    assert(bigIdHeap.peek(out) && out.complaintId == "CMP-10001");

    assert(bigIdHeap.updatePriority("CMP-10001", 3));
    assert(bigIdHeap.isValidHeap());
    assert(bigIdHeap.peek(out) && out.complaintId == "CMP-9998");

    assert(bigIdHeap.remove("CMP-9999"));
    assert(bigIdHeap.isValidHeap());
    assert(bigIdHeap.remove("CMP-9998"));
    assert(bigIdHeap.isValidHeap());
    assert(bigIdHeap.pop(out) && out.complaintId == "CMP-10000");
    assert(bigIdHeap.pop(out) && out.complaintId == "CMP-10001");

    // 6. Regression: RoutineQueue numeric tie-break beyond CMP-9999 & O(n) removal/ordered insert
    RoutineQueue bigRq(4);
    assert(bigRq.enqueueBySubmissionOrder("CMP-10000", t0));
    assert(bigRq.enqueueBySubmissionOrder("CMP-9999", t0));
    assert(bigRq.enqueueBySubmissionOrder("CMP-10001", t0));
    std::vector<QueueEntry> rqSnap = bigRq.getAllEntries();
    assert(rqSnap.size() == 3);
    assert(rqSnap[0].complaintId == "CMP-9999");
    assert(rqSnap[1].complaintId == "CMP-10000");
    assert(rqSnap[2].complaintId == "CMP-10001");

    // Large batch wrap-around + removal test
    RoutineQueue batchRq(8);
    for (int i = 0; i < 300; ++i) {
        assert(batchRq.enqueue("CMP-" + std::to_string(2000 + i), t0 + i));
    }
    for (int i = 0; i < 100; ++i) {
        assert(batchRq.dequeue(qOut));
    }
    assert(batchRq.remove("CMP-2150"));
    assert(!batchRq.contains("CMP-2150"));
    assert(batchRq.size() == 199);

    std::cout << "ALL_DSA_TESTS_PASSED\n";
    return 0;
}
