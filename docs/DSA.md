# HostelOS — Data Structures and Algorithms

Every data structure in `backend/dsa/` is actively used in live HostelOS workflows—none are standalone demonstration stubs. All complexities below are derived directly from the current source implementations.

---

## Summary Table

| Data Structure | Source File | Active Operational Use | Key Time Complexities | Space Complexity |
|---|---|---|---|---|
| **Binary Min-Heap** (`PriorityHeap`) | `backend/dsa/PriorityHeap.h` | Prioritizes pending `P1`–`P3` complaints | `peek()` $O(1)$, `pop()` $O(\log n)$, `push()` / `updatePriority()` / `remove()` $O(n)$, `getOrderedEntries()` $O(n \log n)$ | $O(n)$ |
| **Hash Table** (`ComplaintHashTable<T>`) | `backend/dsa/ComplaintHashTable.h` | Indexing users, students, roll numbers, complaints, blocks, rooms, allocations, transfers, mess, leaves, and campus nodes | `insert()` / `upsert()` / `find()` / `contains()` / `remove()` $O(1)$ avg / $O(n)$ worst; `rehash()` $O(n)$ | $O(n + B)$ |
| **Circular-Buffer FIFO Queue** (`RoutineQueue`) | `backend/dsa/RoutineQueue.h` | Serves routine `P4` pending complaints in submission order | `peek()` / `dequeue()` $O(1)$, `contains()` $O(1)$ avg, `enqueue()` $O(1)$ amortized, `remove()` / `enqueueBySubmissionOrder()` $O(n)$ | $O(n)$ |
| **LIFO Stack** (`UndoStack`) | `backend/dsa/UndoStack.h` | Undoes eligible Warden `Pending -> In Progress` complaint transitions | `push()` / `pop()` / `peek()` / `isEmpty()` $O(1)$, `invalidateComplaint()` $O(n)$ | $O(n)$ |
| **Ordered Circular-Buffer FIFO Queue** (`PendingLeaveQueue`) | `backend/dsa/PendingLeaveQueue.h` | Preserves FIFO review order of pending leave requests across edits & restarts | `peekFront()` / `dequeueFront()` $O(1)$, `contains()` $O(1)$ avg, `enqueue()` $O(1)$ amortized monotonic / $O(n \log n)$ out-of-order, `removeById()` $O(1)$ front / $O(n)$ middle | $O(n)$ |
| **Weighted Adjacency-List Graph + Dijkstra** (`CampusGraph`) | `backend/dsa/CampusGraph.h` | Computes shortest campus walking distance for Wardens and Students | `hasNode()` / `getNode()` / `addNode()` $O(1)$ avg, `addEdge()` / `updateEdge()` / `removeEdge()` $O(\deg(u) + \deg(v))$, `removeNode()` $O(V + E \cdot D)$*, `shortestPath()` $O((V + E) \log V)$ | $O(V + E)$ |

*\*Where $D$ is maximum vertex degree (`removeNode` rebuilds the graph by calling `addEdge`, which checks duplicate edges in $O(\deg(u))$ time).*

---

## 1. `PriorityHeap` — Binary Min-Heap

- **File**: `backend/dsa/PriorityHeap.h`
- **Purpose**: Keeps urgent pending complaints (`P1` Critical, `P2` High, `P3` Medium) ordered ahead of lower-priority items while breaking ties fairly.
- **Implementation**: Backed by `std::vector<HeapEntry>` (`complaintId`, `priorityRank`, `createdAt`). Ordering rule (`hasHigherPriority`):
  1. Lower `priorityRank` wins (`1` = `P1` before `2` = `P2` before `3` = `P3`).
  2. Earlier `createdAt` timestamp wins (FCFS).
  3. Numeric complaint ID tie-breaker via `Complaint::compareIds()` (handles IDs beyond `CMP-9999`).
- **Operational Workflow**: `ComplaintManager` inserts pending `P1`–`P3` complaints into the heap, updates priority in place on Warden overrides (preventing stale duplicates), removes complaints when moved to `In Progress` / `Resolved` or moved to `P4`, and exposes ordered snapshots via `getOrderedEntries()` on a heap copy without mutating the live structure.
- **Complexity (from code)**:
  - `peek()`: $O(1)$
  - `pop()`: $O(\log n)$ (`siftDown` from root)
  - `push()` / `updatePriority()` / `remove()`: $O(n)$ because `findIndex()` performs a linear scan over `heap` to prevent duplicates/locate the target, followed by $O(\log n)$ `siftUp`/`siftDown`.
  - `getOrderedEntries()`: $O(n \log n)$ (copies heap and pops all $n$ elements).
  - Space: $O(n)$.
- **Why Chosen**: Fast top-priority retrieval and natural priority + FCFS ordering with compact contiguous vector storage and straightforward educational logic.

---

## 2. `ComplaintHashTable<ValueType>` — Separate-Chaining Hash Table

- **File**: `backend/dsa/ComplaintHashTable.h`
- **Purpose**: Provides average constant-time key-value lookup without depending on `std::unordered_map` for core domain indices.
- **Implementation**: `std::vector<std::vector<Entry>>` buckets (default initial capacity `17` prime) using polynomial rolling hash `hash = hash * 131 + unsigned char(ch)` modulo `bucketCount`. Automatically calls `rehash(buckets.size() * 2 + 1)` when `(count + 1) / buckets.size() > 0.75`. Deletion uses swap-with-back inside the bucket (`O(1)` once found).
- **Operational Workflow**:
  - `AuthManager`: 4 indices (`userIdIndex`, `studentIdIndex`, `userIdToStudentIndex`, `rollNoToStudentIndex`).
  - `ComplaintManager`: `idIndex` (`complaintId` → vector index).
  - `RoomManager`: block ID/name, room ID, composite `blockId|roomNumber`, allocation ID, active student allocation, and transfer ID indices.
  - `MessManager`: menu slot index, meal deadline index, composite preference index, finalized count index.
  - `LeaveManager`: `leaveIdIndex`.
  - `RouteManager` & `CampusGraph`: normalized location name index and `nodeId` → adjacency index.
- **Complexity (from code)**:
  - `insert()` / `upsert()` / `find()` / `contains()` / `remove()`: $O(1)$ average (bounded load factor `<= 0.75`), $O(n)$ worst-case if all keys collide.
  - `rehash()`: $O(n + B)$ when triggered ($O(1)$ amortized per insertion).
  - Space: $O(n + B)$ where $B$ is bucket count.
- **Why Chosen**: Avoids $O(n)$ scans during lookups, duplicate ID checks, ownership validation, and CSV index reconstruction across all modules.

---

## 3. `RoutineQueue` — Circular-Buffer FIFO Queue

- **File**: `backend/dsa/RoutineQueue.h`
- **Purpose**: Processes routine `P4` pending complaints strictly in first-come, first-served order, separate from urgent `P1`–`P3` heap items.
- **Implementation**: `std::vector<QueueEntry>` ring buffer with `head` and `count`, doubling capacity in `grow()`. Pairs the ring buffer with `std::unordered_set<std::string> activeIds` for average $O(1)$ duplicate checks.
- **Operational Workflow**: `ComplaintManager` enqueues newly submitted `P4` complaints at the tail, dequeues or removes items when started/escalated, and uses `enqueueBySubmissionOrder()` when restoring a `P4` complaint during undo or priority downgrade so its original submission position is preserved.
- **Complexity (from code)**:
  - `peek()` / `dequeue()`: $O(1)$.
  - `contains()`: $O(1)$ average.
  - `enqueue()`: $O(1)$ amortized (doubles buffer on `grow()`).
  - `remove()` / `enqueueBySubmissionOrder()`: $O(n)$ single linear pass into a rebuilt buffer.
  - Space: $O(n)$.
- **Why Chosen**: Prevents low-priority routine tickets from starving behind priority reshuffling while keeping order restoration simple and free of $O(n^2)$ shifts.

---

## 4. `UndoStack` — LIFO Stack

- **File**: `backend/dsa/UndoStack.h`
- **Purpose**: Allows Wardens to reverse accidental `Pending -> In Progress` complaint status transitions safely.
- **Implementation**: Backed by `std::vector<UndoRecord>` storing `complaintId`, `previousStatus`, `newStatus`, `actorId`, and `actionTimestamp`.
- **Operational Workflow**: When a Warden moves a complaint from `Pending` to `In Progress`, `ComplaintManager` pushes an `UndoRecord`. `POST /api/complaints/undo` (or console undo) pops the most recent eligible record, logs a `STATUS_UNDO` audit event, and restores the complaint to its heap or routine queue. Resolving a complaint or applying a superseding change calls `invalidateComplaint()` so stale undo records cannot corrupt state.
- **Complexity (from code)**:
  - `push()` / `pop()` / `peek()` / `isEmpty()`: $O(1)$ (`push` amortized $O(1)$).
  - `invalidateComplaint()`: $O(n)$ linear filter pass.
  - Space: $O(n)$.
- **Why Chosen**: Last-in, first-out semantics match reversing the most recent status transition cleanly.

---

## 5. `PendingLeaveQueue` — Ordered Circular-Buffer FIFO Queue

- **File**: `backend/dsa/PendingLeaveQueue.h`
- **Purpose**: Guarantees Wardens review pending leave applications in fair submission order, even after a student edits a pending request.
- **Implementation**: Ring buffer (`buffer`, `head`, `tail`, `count`) paired with `ComplaintHashTable<bool> memberSet` for duplicate prevention. Orders items by `(createdAt, numeric LV- ID)` via `LeaveRequest::compareIds()`.
- **Operational Workflow**: New leaves append at the tail in $O(1)$ amortized time. Editing a pending leave keeps `createdAt` unchanged, so its queue position never resets. Cancelling or deciding a leave calls `removeById()`. When loading out-of-order records during recovery, `enqueue()` falls back to sorting via `std::sort`.
- **Complexity (from code)**:
  - `peekFront()` / `dequeueFront()`: $O(1)$.
  - `contains()`: $O(1)$ average.
  - `enqueue()`: $O(1)$ amortized when monotonically newer than current tail; $O(n \log n)$ worst-case when restoring out-of-order via `std::sort`.
  - `removeById()`: $O(1)$ if target is at front; $O(n)$ if cancelled/decided out of front order.
  - Space: $O(n)$.
- **Why Chosen**: Models fair administrative queue review cleanly while preventing duplicate IDs and supporting edit-safe ordering.

---

## 6. `CampusGraph` — Weighted Undirected Adjacency-List Graph + Dijkstra

- **File**: `backend/dsa/CampusGraph.h`
- **Purpose**: Models campus locations and walking pathway distances (in metres) to compute shortest routes for both Wardens and Students.
- **Implementation**:
  - Vertices stored in `std::vector<CampusNode> nodes`, indexed by `ComplaintHashTable<std::size_t> nodeIndex`.
  - Edges stored as undirected adjacency lists `std::vector<std::vector<Neighbor>> adj` (`toIdx`, `long long weight`), rejecting non-positive weights, self-loops, and duplicate edges.
  - `shortestPath()` runs **Dijkstra's algorithm** using `std::priority_queue` (min-heap on `(distance, nodeId)`), tracking `dist`, `parent`, and `visited`.
  - Uses overflow-safe relaxation: `if (dist[cur.u] > INF - nb.weight) continue;` before computing candidate distances.
  - Deterministically breaks equal-distance ties by lexicographical `nodeId` order.
  - Handles empty graphs, invalid source/destination IDs, unreachable/disconnected locations, and `source == destination` (`0 m`).
- **Operational Workflow**: Exposed via `RouteManager` and `HostelBackend`. Both authenticated Students and Wardens can query read-only shortest paths (`GET /api/campus`, `GET /api/routes`), while Wardens manage graph locations/pathways and complaint-block routing (`GET /api/routes/complaint/:complaintId`).
- **Complexity (from code)**:
  - `hasNode()` / `getNode()` / `addNode()`: $O(1)$ average.
  - `hasEdge()` / `addEdge()` / `updateEdge()` / `removeEdge()`: $O(\deg(u) + \deg(v))$.
  - `removeNode()`: Rebuilds graph excluding target vertex and its incident edges — $O(V + E \cdot D)$ worst-case where $D$ is maximum degree ($O(V + E)$ on typical sparse campus graphs).
  - `shortestPath()` (Dijkstra): $O((V + E) \log V)$ time, $O(V + E)$ space.
- **Why Chosen**: Campus pathway networks are sparse ($E \ll V^2$), making adjacency lists far more space-efficient than adjacency matrices, while Dijkstra with a binary min-heap finds exact shortest paths for positive edge weights.
