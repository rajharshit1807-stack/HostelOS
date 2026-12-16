# HostelOS

**Smarter hostel management through data structures and analytics.**  
HostelOS is an independent C++17, OOP, DSA, and CSV-backed hostel management system built step by step against `docs/PRD.md` (v2.0).

---

## Current Project Progress

- **Completed (Day 1–Day 3 — Complaint Management System):**
  - Core OOP user & complaint foundation (`User`, `Student`, `Warden`, `Complaint`, `ComplaintEvent`) with strict encapsulation, input/timestamp validation, rule-based priority assignment, safety hazard locking, and three-stage complaint lifecycle (`Pending` → `In Progress` → `Resolved`).
  - Educational DSA layer: Binary Min-Heap (`P1`–`P3`), Circular-Buffer FIFO Queue (`P4`), Separate-Chaining Hash Table with dynamic rehashing, and Undo Stack.
  - Reusable RFC-4180 UTF-8 CSV persistence layer (`complaints.csv`, `complaint_history.csv`, `settings.csv`) with `.commit_journal`, `.tmp` + `.bak` staged writes, recovery on restart, and corruption detection.
  - `ComplaintManager` service layer and automated test suites (`test_foundation`, `test_dsa`, `test_csv_storage`, `test_complaint_manager`).
- **Completed (Day 4 — Room Management System):**
  - Room models (`HostelBlock`, `Room`, `RoomAvailabilityView`, `RoomAllocation`, `RoomTransferRequest`) supporting dynamic room capacities (1, 2, 3, 4, 6+ beds), active/inactive blocks and rooms, and reconstructed occupancy from active allocations.
  - `RoomRepository` managing `hostel_blocks.csv`, `rooms.csv`, `room_allocations.csv`, `room_transfers.csv`, and room counters in `settings.csv` via `.room_commit_journal` with cross-repository `settings.csv` key isolation.
  - `RoomManager` enforcing known demo user validation, student privacy (no occupant IDs exposed to students), single active allocation per student, no overbooking, atomic room transfers, auto-closure of pending transfers on room vacate, and `ROOM-03` allocation checks before room-specific complaint submission.
  - Console integration (`backend/main.cpp`) and automated `test_room_management.cpp`.
- **Completed (Day 5 — Mess Management, Leave Management & Storage Safety Hardening):**
  - Shared `settings.csv` transaction hardening across all 4 repositories (`CsvUtils`): repository-scoped temp/backup files (`settings.csv.<tag>.tmp/.bak`), cross-repository unresolved journal checks, permitted target validation, duplicate settings key rejection, malformed backup rejection, idempotent recovery, and legacy 2-field journal compatibility (single-process model).
  - Leave models & FIFO queue (`LeaveRequest`, `PendingLeaveQueue`): strict 4-status lifecycle (`Pending`, `Approved`, `Rejected`, `Cancelled`), `departureAt < returnAt` & interval overlap validation, Student edit/cancel preserving `createdAt` & FIFO position, mandatory rejection reasons, scheduled active leave window queries, and `LeaveRepository` + `LeaveManager` (`leave_requests.csv`, `.leave_commit_journal`, `nextLeaveNum`).
  - Mess models & manager (`MessMenuEntry`, `MealDeadline`, `MealPreference`, `MealCountRecord`, `MessRepository`, `MessManager`): 21 weekly menu slots (`"Menu not configured"` enabled defaults), Asia/Kolkata (`UTC+05:30`) defaults (`Breakfast 22:00/-1/07:30`, `Lunch 09:00/0/12:30`, `Dinner 16:00/0/19:30`), cutoff-enforced opt-outs/cancellations, cross-module eligibility with `RoomAllocation` & approved `LeaveRequest` `[departureAt, returnAt)` without double-counting, historical missed-cutoff finalization reconstructed as of `cutoffAt` with `messInitializedAt`/`messFinalizedAt` watermark guards, and formula-injection-safe export (`CsvUtils::serializeExportRow`).
  - Console portal integration (`backend/main.cpp`) and automated test suites (`test_leave_management.cpp`, `test_mess_management.cpp`).
- **Upcoming:** Campus route optimization (Dijkstra), User registration & Argon2id/bcrypt authentication, Analytics/Reporting, Crow REST API, and Vanilla HTML/CSS/JS frontend.

---

## Project Structure

```text
HostelOS/
  backend/
    User.h
    Student.h
    Warden.h
    Complaint.h
    main.cpp
    models/
      ComplaintEvent.h
      HostelBlock.h
      Room.h
      RoomAllocation.h
      RoomTransferRequest.h
      MessMenuEntry.h
      MealDeadline.h
      MealPreference.h
      MealCountRecord.h
      LeaveRequest.h
    dsa/
      PriorityHeap.h
      ComplaintHashTable.h
      RoutineQueue.h
      UndoStack.h
      PendingLeaveQueue.h
    storage/
      CsvUtils.h
      CsvUtils.cpp
      ComplaintRepository.h
      ComplaintRepository.cpp
      RoomRepository.h
      RoomRepository.cpp
      LeaveRepository.h
      LeaveRepository.cpp
      MessRepository.h
      MessRepository.cpp
    managers/
      ComplaintManager.h
      ComplaintManager.cpp
      RoomManager.h
      RoomManager.cpp
      LeaveManager.h
      LeaveManager.cpp
      MessManager.h
      MessManager.cpp
    tests/
      test_foundation.cpp
      test_dsa.cpp
      test_csv_storage.cpp
      test_complaint_manager.cpp
      test_room_management.cpp
      test_leave_management.cpp
      test_mess_management.cpp
  samples/
    complaints.csv
    complaint_history.csv
    hostel_blocks.csv
    rooms.csv
    room_allocations.csv
    room_transfers.csv
    mess_menu.csv
    meal_deadlines.csv
    meal_preferences.csv
    meal_counts.csv
    leave_requests.csv
  data/                  # Runtime CSVs, backups, and commit journals (git-ignored)
  docs/
    PRD.md
  README.md
  .gitignore
```

---

## Compilation & Execution Instructions

Requires `g++` supporting C++17 (tested with MSYS2 UCRT64 `g++` on Windows).

### Build the Console Application

```powershell
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/main.cpp -o backend/hostelos.exe
```

### Run the Console Application

```powershell
.\backend\hostelos.exe
```

Optional isolated data directory (useful for manual testing without touching `data/`):

```powershell
.\backend\hostelos.exe --data-dir backend/tests/tmp_manual_data
```

On first launch, missing CSV headers (plus the 21 enabled `"Menu not configured"` menu rows and 3 Asia/Kolkata default meal deadlines) are initialized cleanly inside `data/` with no pre-seeded blocks, rooms, allocations, complaints, opt-outs, finalized counts, or leave requests. Fictional demo templates are stored in `samples/`.

---

## Running the Tests

```powershell
# 1. Foundation model & rule tests
g++ -std=c++17 -Wall -Wextra -I backend backend/tests/test_foundation.cpp -o backend/tests/test_foundation.exe
.\backend\tests\test_foundation.exe

# 2. Data structure tests (Binary Heap, Hash Table, FIFO Queue, Undo Stack)
g++ -std=c++17 -Wall -Wextra -I backend backend/tests/test_dsa.cpp -o backend/tests/test_dsa.exe
.\backend\tests\test_dsa.exe

# 3. CSV parser, storage safety, recovery, and cross-repo transaction isolation tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/tests/test_csv_storage.cpp -o backend/tests/test_csv_storage.exe
.\backend\tests\test_csv_storage.exe

# 4. ComplaintManager end-to-end, ownership, SLA, undo, and restart tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/managers/ComplaintManager.cpp backend/tests/test_complaint_manager.cpp -o backend/tests/test_complaint_manager.exe
.\backend\tests\test_complaint_manager.exe

# 5. RoomManager, allocations, transfers, privacy, occupancy reconstruction, and coexistence tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/tests/test_room_management.cpp -o backend/tests/test_room_management.exe
.\backend\tests\test_room_management.exe

# 6. LeaveManager lifecycle, FIFO edits, overlaps, privacy, and recovery tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/tests/test_leave_management.cpp -o backend/tests/test_leave_management.exe
.\backend\tests\test_leave_management.exe

# 7. MessManager opt-outs, partial-day leave integration, missed-cutoff reconstruction, and sample checks
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/tests/test_mess_management.cpp -o backend/tests/test_mess_management.exe
.\backend\tests\test_mess_management.exe
```

---

## Data Structures Implemented

| Data Structure | File | Purpose | Time Complexities |
|---|---|---|---|
| **Binary Min-Heap** | `backend/dsa/PriorityHeap.h` | Prioritizes pending `P1`–`P3` complaints (`P1 > P2 > P3`, FCFS + numeric ID tie-break) | `peek()` O(1), `pop()` O(log n), `push()` O(n) dup-check + O(log n) sift, `getOrderedEntries()` O(n log n) |
| **Hash Table** | `backend/dsa/ComplaintHashTable.h` | Separate-chaining hash map with dynamic rehashing (load factor > 0.75) used by Complaint, Room, Leave, and Mess managers | `insert()` / `find()` / `remove()` O(1) average, O(n) worst case |
| **FIFO Routine Queue** | `backend/dsa/RoutineQueue.h` | Circular-buffer FIFO queue for routine `P4` pending complaints | `dequeue()` / `peek()` O(1), `enqueue()` O(1) amortized, `remove()` / `enqueueBySubmissionOrder()` O(n) |
| **Pending Leave FIFO Queue** | `backend/dsa/PendingLeaveQueue.h` | Circular-buffer FIFO queue + hash set preserving pending leave order across edits and restarts | `peekFront()` / `dequeueFront()` O(1), `enqueue()` O(1) amortized monotonic / O(n log n) out-of-order, `removeById()` O(1) front / O(n) middle |
| **Undo Stack** | `backend/dsa/UndoStack.h` | LIFO stack tracking eligible warden `Pending -> In Progress` complaint transitions | `push()` / `pop()` / `peek()` O(1), `invalidateComplaint()` O(n) |
| **Dynamic Vector** | `backend/models/Room.h` | Stores dynamic `occupantIds` per room with no fixed bed limit | `addOccupant()` O(k) due to duplicate occupant search (`vector::push_back` is amortized O(1)); `removeOccupant()` O(k), where k = occupancy |

Note on persistence cost: mutating manager operations perform atomic staged full-file CSV rewrites across their repository CSV files (`O(R)` total records serialized + `O(K)` settings keys parsed per save).

---

## CSV Storage Structure

Runtime data is stored in `data/` (excluded from Git via `.gitignore`).

- **`complaints.csv`** — `complaintId,studentId,roomNumber,category,issue,description,priority,status,safetyHazard,needsWardenReview,createdAt,deadlineAt,startedAt,resolvedAt,updatedAt,resolutionNotes`
- **`complaint_history.csv`** — `eventId,complaintId,actorId,eventType,oldValue,newValue,reason,createdAt`
- **`hostel_blocks.csv`** — `blockId,name,nodeId,active`
- **`rooms.csv`** — `roomId,blockId,roomNumber,capacity,active`
- **`room_allocations.csv`** — `allocationId,studentId,roomId,startAt,endAt`
- **`room_transfers.csv`** — `transferId,studentId,fromRoomId,toRoomId,reason,status,createdAt,decidedAt,decidedBy,decisionNote`
- **`mess_menu.csv`** — `weekday,meal,menuText,enabled`
- **`meal_deadlines.csv`** — `meal,cutoffTime,dayOffset,serviceTime`
- **`meal_preferences.csv`** — `studentId,mealDate,meal,attending,updatedAt`
- **`meal_counts.csv`** — `mealDate,meal,finalCount,cutoffAt,finalisedAt`
- **`leave_requests.csv`** — `leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote`
- **`settings.csv`** — `key,value` (persists ID counters `nextComplaintNum`, `nextEventNum`, `nextBlockNum`, `nextRoomNum`, `nextAllocationNum`, `nextTransferNum`, `nextLeaveNum`, mess configuration `messInitializedAt`, `messFinalizedAt`, `messTimezoneOffsetMinutes`, and unrelated settings)

---

## Current Limitations

- **Single-process persistence only**: File commits and journals protect crash recovery for one HostelOS process at a time, not concurrent multi-process writers.
- Uses demo accounts (`STU-101`, `STU-102`, `STU-103`, `WRD-01`); full registration, password hashing, and session auth are deferred to a later phase.
- `nodeId` in `hostel_blocks.csv` remains empty until Campus Graph / Route Optimisation is implemented.
- Leave Management tracks only scheduled windows (`Pending`, `Approved`, `Rejected`, `Cancelled`) per PRD v2.0; physical gate check-out/check-in is deferred.
- Campus Routing, Analytics Dashboard, Crow REST API, and Frontend are not yet implemented.
