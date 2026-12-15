# HostelOS

**Smarter hostel management through data structures and analytics.**  
HostelOS is an independent C++17, OOP, DSA, and CSV-backed hostel management system built step by step against `docs/PRD.md` (v2.0).

---

## Current Project Progress

- **Completed (Day 1–Day 3):**
  - Core OOP user & complaint foundation (`User`, `Student`, `Warden`, `Complaint`, `ComplaintEvent`) with strict encapsulation, input/timestamp validation, rule-based priority assignment, safety hazard locking, and three-stage complaint lifecycle (`Pending` → `In Progress` → `Resolved`).
  - Educational DSA layer: Binary Min-Heap (`P1`–`P3`), Circular-Buffer FIFO Queue (`P4`), Separate-Chaining Hash Table with dynamic rehashing, and Undo Stack.
  - Reusable RFC-4180 UTF-8 CSV persistence layer (`complaints.csv`, `complaint_history.csv`, `settings.csv`) with safe `.tmp` + `.bak` writes, staged multi-file rollback, corruption detection, and index/undo reconstruction on restart.
  - `ComplaintManager` service layer and interactive console application (`backend/main.cpp`) with demo Student and Warden portals.
  - Automated assertion test suites in `backend/tests/`.
- **Upcoming:** Room management, Mess management, Leave management, Campus route optimization (Dijkstra), User registration & Argon2id/bcrypt authentication, Analytics/Reporting, Crow REST API, and Vanilla HTML/CSS/JS frontend.

---

## Backend Folder Structure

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
    dsa/
      PriorityHeap.h
      ComplaintHashTable.h
      RoutineQueue.h
      UndoStack.h
    storage/
      CsvUtils.h
      CsvUtils.cpp
      ComplaintRepository.h
      ComplaintRepository.cpp
    managers/
      ComplaintManager.h
      ComplaintManager.cpp
    tests/
      test_foundation.cpp
      test_dsa.cpp
      test_csv_storage.cpp
      test_complaint_manager.cpp
  samples/
    complaints.csv
    complaint_history.csv
  data/                  # Runtime CSVs and backups (git-ignored)
  docs/
    PRD.md
  README.md
  .gitignore
```

---

## Compilation Instructions

Requires `g++` supporting C++17 (tested with MSYS2 UCRT64 `g++` on Windows).

### Build the Console Application

```powershell
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/managers/ComplaintManager.cpp backend/main.cpp -o backend/hostelos.exe
```

### Run the Console Application

```powershell
.\backend\hostelos.exe
```

On startup, `data/complaints.csv`, `data/complaint_history.csv`, and `data/settings.csv` are automatically initialized with headers if missing.

---

## Running the Tests

Each test suite uses isolated temporary data and can be compiled and executed independently:

```powershell
# 1. Foundation model & rule tests
g++ -std=c++17 -Wall -Wextra -I backend backend/tests/test_foundation.cpp -o backend/tests/test_foundation.exe
.\backend\tests\test_foundation.exe

# 2. Data structure tests (Binary Heap, Hash Table, FIFO Queue, Undo Stack)
g++ -std=c++17 -Wall -Wextra -I backend backend/tests/test_dsa.cpp -o backend/tests/test_dsa.exe
.\backend\tests\test_dsa.exe

# 3. CSV parser, safe write, recovery, and persistence tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/tests/test_csv_storage.cpp -o backend/tests/test_csv_storage.exe
.\backend\tests\test_csv_storage.exe

# 4. ComplaintManager end-to-end, ownership, SLA, undo, and restart tests
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/managers/ComplaintManager.cpp backend/tests/test_complaint_manager.cpp -o backend/tests/test_complaint_manager.exe
.\backend\tests\test_complaint_manager.exe
```

---

## Data Structures Implemented

| Data Structure | File | Purpose | Time Complexities |
|---|---|---|---|
| **Binary Min-Heap** | `backend/dsa/PriorityHeap.h` | Prioritizes pending `P1`–`P3` complaints (`P1 > P2 > P3`, ties broken by earliest `createdAt`, then `complaintId`) | `peek()` O(1), `pop()` O(log n), `push()` O(n) dup-check + O(log n) sift, `getOrderedEntries()` O(n log n) |
| **Hash Table** | `backend/dsa/ComplaintHashTable.h` | Fast complaint lookup by `complaintId` using separate chaining and dynamic rehashing (load factor > 0.75) | `insert()` / `find()` / `remove()` O(1) average, O(n) worst case |
| **FIFO Routine Queue** | `backend/dsa/RoutineQueue.h` | Circular-buffer FIFO queue for routine `P4` pending complaints | `dequeue()` / `peek()` O(1), `enqueue()` O(n) dup-check + O(1) amortized push, `remove()` O(n) |
| **Undo Stack** | `backend/dsa/UndoStack.h` | LIFO stack tracking eligible warden `Pending -> In Progress` transitions for audited undo | `push()` / `pop()` / `peek()` O(1), `invalidateComplaint()` O(n) |

---

## CSV Storage Structure

Runtime data is stored in `data/` (excluded from Git via `.gitignore`). Fictional demo templates are stored in `samples/`.

- **`complaints.csv`**
  `complaintId,studentId,roomNumber,category,issue,description,priority,status,safetyHazard,needsWardenReview,createdAt,deadlineAt,startedAt,resolvedAt,updatedAt,resolutionNotes`
- **`complaint_history.csv`**
  `eventId,complaintId,actorId,eventType,oldValue,newValue,reason,createdAt`
- **`settings.csv`**
  `key,value` (persists `nextComplaintNum` and `nextEventNum` counters across restarts)

All timestamps use ISO 8601 UTC (`YYYY-MM-DDTHH:MM:SSZ`), optional unset timestamps are empty strings, and fields containing commas, quotes, or newlines are RFC-4180 quoted. Writes use a staged `.tmp` + `.bak` commit with rollback on failure.

---

## Current Limitations

- Uses hardcoded demo accounts (`STU-101`, `STU-102`, `WRD-01`); full registration, password hashing, and session authentication are not yet implemented.
- Resolution targets (`P1=1h`, `P2=4h`, `P3=24h`, `P4=24h`) are fixed defaults until the Settings module is built.
- Room, Mess, Leave, Campus Routing, Analytics Dashboard, Crow REST API, and Frontend are not yet implemented.
