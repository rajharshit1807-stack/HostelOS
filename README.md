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
  - `RoomManager` enforcing known user validation, student privacy (no occupant IDs exposed to students), single active allocation per student, no overbooking, rollback-protected room transfers, auto-closure of pending transfers on room vacate, and `ROOM-03` allocation checks before room-specific complaint submission.
  - Console integration (`backend/main.cpp`) and automated `test_room_management.cpp`.
- **Completed (Day 5 — Mess Management, Leave Management & Storage Safety Hardening):**
  - Shared `settings.csv` transaction hardening across all 4 repositories (`CsvUtils`): repository-scoped temp/backup files (`settings.csv.<tag>.tmp/.bak`), cross-repository unresolved journal checks, permitted target validation, duplicate settings key rejection, malformed backup rejection, idempotent recovery, and legacy 2-field journal compatibility (single-process model).
  - Leave models & FIFO queue (`LeaveRequest`, `PendingLeaveQueue`): strict 4-status lifecycle (`Pending`, `Approved`, `Rejected`, `Cancelled`), `departureAt < returnAt` & interval overlap validation, Student edit/cancel preserving `createdAt` & FIFO position, mandatory rejection reasons, scheduled active leave window queries, and `LeaveRepository` + `LeaveManager` (`leave_requests.csv`, `.leave_commit_journal`, `nextLeaveNum`).
  - Mess models & manager (`MessMenuEntry`, `MealDeadline`, `MealPreference`, `MealCountRecord`, `MessRepository`, `MessManager`): 21 weekly menu slots (`"Menu not configured"` enabled defaults), Asia/Kolkata (`UTC+05:30`) defaults (`Breakfast 22:00/-1/07:30`, `Lunch 09:00/0/12:30`, `Dinner 16:00/0/19:30`), cutoff-enforced opt-outs/cancellations, cross-module eligibility with `RoomAllocation` & approved `LeaveRequest` `[departureAt, returnAt)` without double-counting, historical missed-cutoff finalization reconstructed as of `cutoffAt` with `messInitializedAt`/`messFinalizedAt` watermark guards, and formula-injection-safe export (`CsvUtils::serializeExportRow`).
  - Console portal integration (`backend/main.cpp`) and automated test suites (`test_leave_management.cpp`, `test_mess_management.cpp`).
- **Completed (Day 6 — Campus Routing, User Auth, Analytics & Unified Backend Integration):**
  - **Campus Route Optimization (`ROUTE-01..03`)**: `CampusNode`, `CampusEdge`, weighted undirected adjacency-list graph `CampusGraph` with hash-indexed vertices (`O(1)` avg) and overflow-safe Dijkstra shortest-path computation (`std::priority_queue`, `O((V + E) log V)`), `RouteRepository` (`campus_nodes.csv`, `campus_edges.csv`, `.route_commit_journal`), `RouteManager` (Warden-restricted graph mutations & route queries), `HostelBlock::nodeId` linking, and maintenance-office-to-complaint-block routing.
  - **User Management & Authentication (`USER-01..04`)**: `PasswordHasher` using installed **OpenSSL 3.6.3 `libcrypto`** (`EVP_KDF` **Argon2id**, 16-byte CSPRNG salt via `RAND_bytes`, 32-byte derived key, `m=19456` KiB >= 19 MiB, `t=3`, `p=1`, PHC encoding, `CRYPTO_memcmp` constant-time verify, parameter/resource bound validation, CSPRNG hex session tokens), `UserAccount`, `PublicUserView` (hash-free external DTO), `StudentProfile`, `AuthSession`, `UserRepository` (`users.csv`, `students.csv`, `.user_commit_journal`), and `AuthManager` (First-Time Warden bootstrap locked strictly to uninitialized installs, student registration blocked until Warden setup completes, legacy `STU-*`/`WRD-*` ID reservation, Pending/Rejected/inactive gating, last active Warden & active-allocation deactivation guards, canonical account-level failed-login throttling across `userId`/`studentId`/`rollNumber` with bounded unknown tracking, token expiry & logout invalidation).
  - **Analytics & Reporting (`REPORT`)**: Read-only `AnalyticsManager` producing structured DTOs (`ComplaintAnalytics`, `RoomAnalytics`, `MessAnalytics`, `LeaveAnalytics`, `HostelOverview`) from authoritative manager records with safe zero-denominator `N/A` handling, reliable resolution-time checks, clear planned-demand vs. actual-consumption distinction, and formula-safe CSV exports (`CsvUtils::serializeExportRow`).
  - **Unified Backend & Console (`HostelBackend`, `main.cpp`)**: Session-enforced facade entry point across all 7 modules (no raw unauthenticated manager getters exposed to callers) with `std::recursive_mutex` serialization, `PublicUserView` external DTOs, paired student-approval + room-allocation compensating rollback consistency, legacy-ID collision prevention, propagated `finalizeDueMealCounts()` errors, updated authenticated Student & Warden menus, and automated tests (`test_route_management`, `test_auth_management`, `test_analytics_integration`).
- **Upcoming:** Day 7 — Crow REST API server integration and Vanilla HTML/CSS/JS frontend.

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
      CampusNode.h
      CampusEdge.h
      UserAccount.h
      StudentProfile.h
      AuthSession.h
      AnalyticsModels.h
    dsa/
      PriorityHeap.h
      ComplaintHashTable.h
      RoutineQueue.h
      UndoStack.h
      PendingLeaveQueue.h
      CampusGraph.h
    security/
      PasswordHasher.h
      PasswordHasher.cpp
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
      RouteRepository.h
      RouteRepository.cpp
      UserRepository.h
      UserRepository.cpp
    managers/
      ComplaintManager.h
      ComplaintManager.cpp
      RoomManager.h
      RoomManager.cpp
      LeaveManager.h
      LeaveManager.cpp
      MessManager.h
      MessManager.cpp
      RouteManager.h
      RouteManager.cpp
      AuthManager.h
      AuthManager.cpp
      AnalyticsManager.h
      AnalyticsManager.cpp
      HostelBackend.h
      HostelBackend.cpp
    tests/
      test_foundation.cpp
      test_dsa.cpp
      test_csv_storage.cpp
      test_complaint_manager.cpp
      test_room_management.cpp
      test_leave_management.cpp
      test_mess_management.cpp
      test_route_management.cpp
      test_auth_management.cpp
      test_analytics_integration.cpp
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
    campus_nodes.csv
    campus_edges.csv
  data/                  # Runtime CSVs, backups, and commit journals (git-ignored)
  docs/
    PRD.md
  README.md
  .gitignore
```

---

## Compilation & Execution Instructions

Requires `g++` supporting C++17 and **OpenSSL 3 `libcrypto`** (`-lcrypto`, verified with MSYS2 UCRT64 `g++` 16.1.0 + OpenSSL 3.6.3 on Windows for native `ARGON2ID` `EVP_KDF` and `RAND_bytes`; ensure the OpenSSL runtime DLL directory is on `PATH` when running binaries).

### Build the Console Application

```powershell
g++ -std=c++17 -Wall -Wextra -I backend backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/RouteRepository.cpp backend/storage/UserRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/RouteManager.cpp backend/managers/AuthManager.cpp backend/managers/AnalyticsManager.cpp backend/managers/HostelBackend.cpp backend/main.cpp -lcrypto -o backend/hostelos.exe
```

### Run the Console Application

```powershell
.\backend\hostelos.exe
```

Optional isolated data directory (useful for manual testing without touching `data/`):

```powershell
.\backend\hostelos.exe --data-dir backend/tests/tmp_manual_data
```

On first launch on a genuinely clean installation, HostelOS initializes empty CSVs (plus default enabled weekly menu slots & Asia/Kolkata deadlines) and prompts once to create the initial **Warden** account (`authBootstrapped=1` locks initial setup afterward with zero hardcoded credentials). Fictional campus and module CSV fixtures are stored in `samples/`.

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

# 8. Campus Route Optimization (Adjacency List Graph, Overflow-safe Dijkstra, Block linking, Crash recovery)
g++ -std=c++17 -Wall -Wextra -I backend backend/storage/CsvUtils.cpp backend/storage/RoomRepository.cpp backend/storage/RouteRepository.cpp backend/managers/RoomManager.cpp backend/managers/RouteManager.cpp backend/tests/test_route_management.cpp -o backend/tests/test_route_management.exe
.\backend\tests\test_route_management.exe

# 9. User Management & Authentication (Argon2id, CSPRNG sessions, Last Warden guard, Throttling, Recovery)
g++ -std=c++17 -Wall -Wextra -I backend backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/RoomRepository.cpp backend/storage/RouteRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/UserRepository.cpp backend/managers/RoomManager.cpp backend/managers/RouteManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/AuthManager.cpp backend/tests/test_auth_management.cpp -lcrypto -o backend/tests/test_auth_management.exe
.\backend\tests\test_auth_management.exe

# 10. Analytics & Unified HostelBackend Integration (Empty/NA, Pair Rollback, Authz, All 7 Modules)
g++ -std=c++17 -Wall -Wextra -I backend backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/RouteRepository.cpp backend/storage/UserRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/RouteManager.cpp backend/managers/AuthManager.cpp backend/managers/AnalyticsManager.cpp backend/managers/HostelBackend.cpp backend/tests/test_analytics_integration.cpp -lcrypto -o backend/tests/test_analytics_integration.exe
.\backend\tests\test_analytics_integration.exe
```

---

## Data Structures Implemented

| Data Structure | File | Purpose | Time Complexities |
|---|---|---|---|
| **Binary Min-Heap** | `backend/dsa/PriorityHeap.h` | Prioritizes pending `P1`–`P3` complaints (`P1 > P2 > P3`, FCFS + numeric ID tie-break) | `peek()` O(1), `pop()` O(log n), `push()` O(n) dup-check + O(log n) sift, `getOrderedEntries()` O(n log n) |
| **Hash Table** | `backend/dsa/ComplaintHashTable.h` | Separate-chaining hash map with dynamic rehashing (load factor > 0.75) indexing users, students, roll numbers, complaints, rooms, mess, leaves, and campus node IDs/names | `insert()` / `find()` / `remove()` O(1) average, O(n) worst case |
| **FIFO Routine Queue** | `backend/dsa/RoutineQueue.h` | Circular-buffer FIFO queue for routine `P4` pending complaints | `dequeue()` / `peek()` O(1), `enqueue()` O(1) amortized, `remove()` / `enqueueBySubmissionOrder()` O(n) |
| **Pending Leave FIFO Queue** | `backend/dsa/PendingLeaveQueue.h` | Circular-buffer FIFO queue + hash set preserving pending leave order across edits and restarts | `peekFront()` / `dequeueFront()` O(1), `enqueue()` O(1) amortized monotonic / O(n log n) out-of-order, `removeById()` O(1) front / O(n) middle |
| **Undo Stack** | `backend/dsa/UndoStack.h` | LIFO stack tracking eligible warden `Pending -> In Progress` complaint transitions | `push()` / `pop()` / `peek()` O(1), `invalidateComplaint()` O(n) |
| **Weighted Adjacency-List Graph + Dijkstra** | `backend/dsa/CampusGraph.h` | Undirected campus network + overflow-safe `std::priority_queue` shortest path | `addNode()` / `hasNode()` O(1) avg, `addEdge()` O(deg(u)+deg(v)), `removeNode()` O(V+E), `shortestPath()` O((V+E) log V) |
| **Dynamic Vector** | `backend/models/Room.h` | Stores dynamic `occupantIds` per room with no fixed bed limit | `addOccupant()` O(k) due to duplicate search (`push_back` amortized O(1)); `removeOccupant()` O(k), where k = occupancy |

Note on persistence cost and durability: mutating manager operations perform staged full-file CSV rewrites across their repository CSV files (`O(R)` total records serialized + `O(K)` settings keys parsed per save) using temporary files, backups, and commit journals for best-effort rollback and startup recovery within a single process. Separate CSV writes and cross-repository operations (such as paired student approval + room allocation compensating rollback) are not filesystem crash-atomic at the OS transaction level.

---

## CSV Storage Structure

Runtime data is stored in `data/` (excluded from Git via `.gitignore`).

- **`users.csv`** — `userId,name,role,passwordHash,approvalStatus,active,createdAt`
- **`students.csv`** — `studentId,userId,rollNumber,preferredRoomId`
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
- **`campus_nodes.csv`** — `nodeId,name,type`
- **`campus_edges.csv`** — `fromNodeId,toNodeId,distanceMetres`
- **`settings.csv`** — `key,value` (ID counters `nextComplaintNum`, `nextEventNum`, `nextBlockNum`, `nextRoomNum`, `nextAllocationNum`, `nextTransferNum`, `nextLeaveNum`, `nextNodeNum`, `nextUserNum`, `nextWardenNum`, `nextStudentNum`, `authBootstrapped`, `messInitializedAt`, `messFinalizedAt`, `messTimezoneOffsetMinutes`, and unrelated keys)

---

## Proposed Crow REST API Mapping (Day 7)

`HostelBackend` (`backend/managers/HostelBackend.h`) exposes session-authorized methods returning `BackendStatus` (`httpStatus` + structured DTOs) directly mappable to Crow routes:

- Auth & Users: `POST /api/auth/setup-warden`, `POST /api/auth/register`, `POST /api/auth/login`, `POST /api/auth/logout`, `GET /api/me`, `PATCH /api/me`, `POST /api/me/password`, `GET /api/students`, `PATCH /api/students/:id/approval`, `PATCH /api/users/:id/active`, `POST /api/wardens`
- Complaints: `GET/POST /api/complaints`, `GET /api/complaints/:id`, `PATCH /api/complaints/:id/status`, `PATCH /api/complaints/:id/priority`, `POST /api/complaints/undo`, `GET /api/complaints/:id/history`
- Rooms: `GET/POST /api/blocks`, `PATCH /api/blocks/:id/node`, `PATCH /api/blocks/:id/active`, `GET/POST /api/rooms`, `PATCH /api/rooms/:id`, `POST /api/allocations`, `DELETE /api/allocations/:studentId`, `GET/POST /api/transfers`, `PATCH /api/transfers/:id/decision`
- Mess & Leave: `GET/PUT /api/mess/menu`, `PUT /api/mess/deadlines`, `GET/POST/DELETE /api/mess/preferences`, `GET /api/mess/counts`, `GET/POST/PATCH/DELETE /api/leaves`, `PATCH /api/leaves/:id/decision`
- Routing & Reports (Warden only): `GET/POST/PATCH/DELETE /api/campus/nodes`, `POST/PATCH/DELETE /api/campus/edges`, `GET /api/routes`, `GET /api/routes/complaint/:id`, `GET /api/reports/overview`, `GET /api/reports/complaints`, `GET /api/reports/rooms`, `GET /api/reports/mess`, `GET /api/reports/leaves`, `GET /api/reports/export/:type`

---

## Current Limitations

- **Single-process persistence only (not crash-atomic across multi-file CSVs)**: `HostelBackend` uses an in-process `std::recursive_mutex` to serialize multi-threaded Crow worker access within one running server process; multi-process concurrent writes are unsupported, and multi-file/cross-repository commits rely on staged backups and best-effort startup journal recovery rather than OS-level atomic transactions.
- **Legacy upgrade ID reconciliation**: When upgrading Day 5 data directories that lack `users.csv`/`students.csv`, `HostelBackend::initialize()` automatically scans `complaints.csv`, `complaint_history.csv`, `room_allocations.csv`, `room_transfers.csv`, `leave_requests.csv`, and `meal_preferences.csv` to reserve pre-existing `STU-*`/`WRD-*` identifiers and advance counters so new registrations never collide with or inherit historical records. Existing legacy student identities should be reconciled deliberately via verified onboarding/admin record import rather than automated ID matching.
- **Day 7 Crow API boundary**: Future HTTP route handlers must authenticate exclusively via `HostelBackend` session-validated methods, respect `canRegisterInitialWarden()` / `registerInitialWarden()` single-bootstrap rules, and return `PublicUserView` rather than internal `UserAccount` credentials.
- Sessions are kept in memory (`AuthManager::activeSessions`) and expire across backend restarts (requiring users to log in again after server reboot).
- Leave Management tracks scheduled windows (`Pending`, `Approved`, `Rejected`, `Cancelled`) per PRD v2.0; physical gate check-out/check-in is out of scope.
- Crow HTTP server and HTML/CSS/JS frontend remain to be implemented in Day 7.
