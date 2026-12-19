<p align="left">
  <img src="./frontend/src/assets/hostelos-logo.svg" alt="HostelOS Logo" width="52" height="52" />
</p>

# HostelOS

**Smart Hostel Management**  
HostelOS is an independent C++17, OOP, DSA, and CSV-backed hostel management system built step by step against `docs/PRD.md` (v2.0).

---

## Current Project Progress

- **Completed (Day 1–Day 3 — Complaint Management System):**
  - Core OOP user & complaint foundation (`User`, `Student`, `Warden`, `Complaint`, `ComplaintEvent`) with strict encapsulation, input/timestamp validation, rule-based priority assignment, safety hazard locking, and three-stage complaint lifecycle (`Pending` → `In Progress` → `Resolved`).
  - Educational DSA layer: Binary Min-Heap (`P1`–`P3`), Circular-Buffer FIFO Queue (`P4`), Separate-Chaining Hash Table with dynamic rehashing, and Undo Stack.
  - Reusable RFC-4180 UTF-8 CSV persistence layer (`complaints.csv`, `complaint_history.csv`, `settings.csv`) with `.commit_journal`, `.tmp` + `.bak` staged writes, recovery on restart, and corruption detection.
  - `ComplaintManager` service layer and automated test suites (`test_foundation`, `test_dsa`, `test_csv_storage`, `test_complaint_manager`).
- **Completed (Day 4 — Room Management System):**
  - Room models (`HostelBlock`, `Room`, `RoomAvailabilityView`, `RoomAllocation`, `RoomTransferRequest`) supporting 1–6 bed integer capacities (Single Occupancy through Six Sharing, rejecting `<=0`, fractional, or `>6` on creation/edits while preserving historical records), active/inactive blocks and rooms, and reconstructed occupancy from active allocations.
  - `RoomRepository` managing `hostel_blocks.csv`, `rooms.csv`, `room_allocations.csv`, `room_transfers.csv`, and room counters in `settings.csv` via `.room_commit_journal` with cross-repository `settings.csv` key isolation.
  - `RoomManager` enforcing known user validation, student privacy (no occupant IDs exposed to students), single active allocation per student, no overbooking, rollback-protected room transfers, auto-closure of pending transfers on room vacate, and `ROOM-03` allocation checks before room-specific complaint submission.
  - Console integration (`backend/main.cpp`) and automated `test_room_management.cpp`.
- **Completed (Day 5 — Mess Management, Leave Management & Storage Safety Hardening):**
  - Shared `settings.csv` transaction hardening across all 4 repositories (`CsvUtils`): repository-scoped temp/backup files (`settings.csv.<tag>.tmp/.bak`), cross-repository unresolved journal checks, permitted target validation, duplicate settings key rejection, malformed backup rejection, idempotent recovery, and legacy 2-field journal compatibility (single-process model).
  - Leave models & FIFO queue (`LeaveRequest`, `PendingLeaveQueue`): strict 4-status lifecycle (`Pending`, `Approved`, `Rejected`, `Cancelled`), `departureAt < returnAt` & interval overlap validation, Student edit/cancel preserving `createdAt` & FIFO position, mandatory rejection reasons, scheduled active leave window queries, and `LeaveRepository` + `LeaveManager` (`leave_requests.csv`, `.leave_commit_journal`, `nextLeaveNum`).
  - Mess models & manager (`MessMenuEntry`, `MealDeadline`, `MealPreference`, `MealCountRecord`, `MessRepository`, `MessManager`): 21 weekly menu slots (`"Menu not configured"` enabled defaults), Asia/Kolkata (`UTC+05:30`) defaults (`Breakfast 22:00/-1/07:30`, `Lunch 09:00/0/12:30`, `Dinner 16:00/0/19:30`), cutoff-enforced opt-outs/cancellations, cross-module eligibility with `RoomAllocation` & approved `LeaveRequest` `[departureAt, returnAt)` without double-counting, historical missed-cutoff finalization reconstructed as of `cutoffAt` with `messInitializedAt`/`messFinalizedAt` watermark guards, and formula-injection-safe export (`CsvUtils::serializeExportRow`).
  - Console portal integration (`backend/main.cpp`) and automated test suites (`test_leave_management.cpp`, `test_mess_management.cpp`).
- **Completed (Day 6 — Campus Routing, User Auth, Analytics & Unified Backend Integration):**
  - **Campus Route Optimization (`ROUTE-01..03`)**: `CampusNode`, `CampusEdge`, weighted undirected adjacency-list graph `CampusGraph` with hash-indexed vertices (`O(1)` avg) and overflow-safe Dijkstra shortest-path computation (`std::priority_queue`, `O((V + E) log V)`), `RouteRepository` (`campus_nodes.csv`, `campus_edges.csv`, `.route_commit_journal`), `RouteManager` (Warden-restricted graph mutations & maintenance complaint routing; authenticated read-only route queries for Students and Wardens via `HostelBackend`), and `HostelBlock::nodeId` linking.
  - **User Management & Authentication (`USER-01..04`)**: `PasswordHasher` using installed **OpenSSL 3.6.3 `libcrypto`** (`EVP_KDF` **Argon2id**, 16-byte CSPRNG salt via `RAND_bytes`, 32-byte derived key, `m=19456` KiB >= 19 MiB, `t=3`, `p=1`, PHC encoding, `CRYPTO_memcmp` constant-time verify, parameter/resource bound validation, CSPRNG hex session tokens), `UserAccount`, `PublicUserView` (hash-free external DTO), `StudentProfile`, `AuthSession`, `UserRepository` (`users.csv`, `students.csv`, `.user_commit_journal`), and `AuthManager` (First-Time Warden bootstrap locked strictly to uninitialized installs, student registration blocked until Warden setup completes, legacy `STU-*`/`WRD-*` ID reservation, Pending/Rejected/inactive gating, last active Warden & active-allocation deactivation guards, canonical account-level failed-login throttling across `userId`/`studentId`/`rollNumber` with bounded unknown tracking, token expiry & logout invalidation).
  - **Analytics & Reporting (`REPORT`)**: Read-only `AnalyticsManager` producing structured DTOs (`ComplaintAnalytics`, `RoomAnalytics`, `MessAnalytics`, `LeaveAnalytics`, `HostelOverview`) from authoritative manager records with safe zero-denominator `N/A` handling, reliable resolution-time checks, clear planned-demand vs. actual-consumption distinction, and formula-safe CSV exports (`CsvUtils::serializeExportRow`).
  - **Unified Backend & Console (`HostelBackend`, `main.cpp`)**: Session-enforced facade entry point across all 7 modules (no raw unauthenticated manager getters exposed to callers) with `std::recursive_mutex` serialization, `PublicUserView` external DTOs, paired student-approval + room-allocation compensating rollback consistency, legacy-ID collision prevention, propagated `finalizeDueMealCounts()` errors, updated authenticated Student & Warden menus, and automated tests (`test_route_management`, `test_auth_management`, `test_analytics_integration`).
- **Completed (Day 7 — Crow REST API Server & Security Layer):**
  - **Dependency Integration (`CrowCpp/Crow v1.3.5` + standalone `Asio 1.38.0-1`)**: Pinned single-header Crow (`backend/third_party/crow/crow_all.h`, BSD 3-Clause License, SHA-256 verified) with `-DASIO_STANDALONE`, retaining zero impact on the independent `hostelos.exe` console build.
  - **HTTP API Architecture (`backend/api/`, `backend/api_server.cpp`)**: `ApiHelpers` (strict JSON body/query/timestamp validation, 64 KiB body cap, Crow `wvalue` serialization excluding all `passwordHash` values), `AuthMiddleware` (`HttpOnly; SameSite=Lax` session cookies, optional `; Secure` flag for HTTPS, server-bound CSPRNG `X-CSRF-Token` validation, strict trusted-origin CORS allowlisting, constant-time `CRYPTO_memcmp` verification), and `HostelApiServer` exposing all 7 backend modules through authenticated `HostelBackend` calls plus `GET /api/health`.
  - **Initial Bootstrap Security**: Unrestricted admin bootstrap is never exposed over HTTP; first-time Warden creation stays restricted to trusted local CLI setup (`hostelos_api.exe --setup-warden` or `hostelos.exe`).
  - **API Testing & Integration Reference**: Live localhost HTTP test suite (`backend/tests/test_api_server.cpp`) verifying auth, cookies, CSRF, CORS, role isolation, concurrent final-bed allocation, all 7 modules, CSV downloads, and restart persistence, documented alongside [docs/FRONTEND_API_GUIDE.md](docs/FRONTEND_API_GUIDE.md).
- **In Progress (Day 7+ — React + TypeScript + Vite Frontend):**
  - **Phase 1 Toolchain & Scaffold Complete**: Installed official Node.js `v26.15.1` LTS (`npm 11.21.3`), scaffolded `frontend/` with React 19, TypeScript, Vite 8, Tailwind CSS v4 (`@tailwindcss/vite`), React Router v7, semantic light/dark design tokens, Vite `/api` proxy (`127.0.0.1:8080`), and `GET /api/health` connectivity.
  - **Phase 2 & Phase 3A Complete (with Post-Review Refinements)**: Session/CSRF-aware API client, light-mode default across both portals (with persistent optional dark mode and zero FOUC), Student registration/pending flows, Warden Student/User approvals & account management, Hostel Block & 1–6 bed Room capacity management, Student Room view & Transfer workflows, expanded Furniture & residential Cleaning complaint options (removing `Hazardous waste` and manual student safety-hazard selection so urgency is strictly backend/Warden controlled), direct Warden complaint queue actions (`Start Work`, `Mark as Resolved` with mandatory notes, clickable details/history, priority override, and stack undo), and role-specific safety instructions.
  - **Phase 3B & 3C Complete (with Final Refinements — Mess, Leave, Campus Navigation & Date/Time Standardization)**: Implemented Student and Warden Mess Management (weekly menu, Asia/Kolkata cutoff deadlines, default-attendance opt-out/restore, leave-exclusion display, simplified expected-meals breakdown without double-counting, finalized counts CSV export), Student and Warden Leave Management (separated `DateInput` `DD-MM-YYYY` + 12-hour `hh:mm AM/PM` IST time pickers for apply & edit pending, FIFO order preservation, direct Approve/Reject with mandatory rejection reason), Campus Routes & Student Navigation (read-only Student access to `GET /api/campus` & `GET /api/routes` with default starting location from linked hostel block via `blockNodeId`, Warden-only graph editing, readable location names without exposed node IDs, compact step-by-step route result card without schematic SVG map), standardized Indian IST presentation format (`DD-MM-YYYY`, `hh:mm AM/PM`, `DD-MM-YYYY, hh:mm AM/PM`, `DD-MM-YYYY to DD-MM-YYYY`) via `frontend/src/utils/format.ts`, locale-independent `DateInput`, and `backend/utils/DisplayFormat.h`, sticky desktop sidebar scrolling, and live Student/Warden dashboard integrations.
  - **Phase 3D Complete (Analytics, Reports & CSV Exports UI)**: Replaced the `/warden/analytics` placeholder with a full Warden-only **Analytics & Reports** module (`Overview`, `Hostel Occupancy`, `Complaints`, `Mess`, `Leave`, and `Reports & Export`) powered by all 5 backend report endpoints and all 5 authoritative CSV download endpoints, lightweight theme-aware HTML/CSS bar & distribution charts (including block-wise occupancy derived from live `/api/blocks` + `/api/rooms`, zero-denominator `N/A` safety, daily/weekly expected meal demand trends with max 366-day validation, separated current vs upcoming approved leaves, standardized `DD-MM-YYYY` IST `DateInput` filters), and live `Bed Occupancy` snapshot integration on the Warden Overview page.
- **Upcoming:** Final project-wide QA, polishing, and release preparation.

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
    api_server.cpp       # Standalone Crow HTTP/JSON REST API server entry point
    api/
      ApiHelpers.h
      ApiHelpers.cpp
      AuthMiddleware.h
      AuthMiddleware.cpp
      ApiServer.h
      ApiRoutes.cpp
    third_party/
      crow/              # Downloaded Crow v1.3.5 crow_all.h + LICENSE (git-ignored)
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
      test_api_server.cpp
  frontend/
    index.html
    package.json
    package-lock.json
    tsconfig.json
    vite.config.ts
    src/
      main.tsx
      App.tsx
      index.css
      api/
      components/
      context/
      pages/
      routes/
      types/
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
    FRONTEND_API_GUIDE.md
  README.md
  .gitignore
```

---

## Compilation & Execution Instructions

Requires `g++` supporting C++17 and **OpenSSL 3 `libcrypto`** (`-lcrypto`, verified with MSYS2 UCRT64 `g++` 16.1.0 + OpenSSL 3.6.3 on Windows for native `ARGON2ID` `EVP_KDF` and `RAND_bytes`; ensure the OpenSSL runtime DLL directory is on `PATH` when running binaries).

For the **Crow REST API (`hostelos_api.exe`)**, two additional header-only dependencies are required (console `hostelos.exe` stays independent without them):

1. **Standalone Asio (`1.38.0-1`)**: Install in MSYS2 UCRT64 without upgrading unrelated packages:
   ```powershell
   C:\msys64\usr\bin\pacman.exe -S --noconfirm --needed mingw-w64-ucrt-x86_64-asio
   ```
2. **Crow (`CrowCpp/Crow v1.3.5`, BSD 3-Clause License)**: Excluded from Git and reproducibly restored to `backend/third_party/crow/`:
   ```powershell
   New-Item -ItemType Directory -Force -Path "backend\third_party\crow" | Out-Null
   curl.exe -fsSL "https://github.com/CrowCpp/Crow/releases/download/v1.3.5/crow_all.h" -o "backend\third_party\crow\crow_all.h"
   curl.exe -fsSL "https://raw.githubusercontent.com/CrowCpp/Crow/v1.3.5/LICENSE" -o "backend\third_party\crow\LICENSE"
   # Expected SHA-256 of crow_all.h: 079b1b59cb7c906f5a1a386bf008cde4f5f21b34dc3d783a022bebd8b330f15e
   (Get-FileHash "backend\third_party\crow\crow_all.h" -Algorithm SHA256).Hash
   ```

### Build the Console Application

```powershell
g++ -std=c++17 -Wall -Wextra -I backend backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/RouteRepository.cpp backend/storage/UserRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/RouteManager.cpp backend/managers/AuthManager.cpp backend/managers/AnalyticsManager.cpp backend/managers/HostelBackend.cpp backend/main.cpp -lcrypto -o backend/hostelos.exe
```

### Build & Run the Crow REST API Server

```powershell
g++ -std=c++17 -Wall -Wextra -DASIO_STANDALONE -D_WIN32_WINNT=0x0A00 -I backend -isystem backend/third_party/crow backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/RouteRepository.cpp backend/storage/UserRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/RouteManager.cpp backend/managers/AuthManager.cpp backend/managers/AnalyticsManager.cpp backend/managers/HostelBackend.cpp backend/api/ApiHelpers.cpp backend/api/AuthMiddleware.cpp backend/api/ApiRoutes.cpp backend/api_server.cpp -lcrypto -lws2_32 -lmswsock -o backend/hostelos_api.exe
```

Run trusted local CLI first-time Warden bootstrap once (required before HTTP registration/login), then start the localhost server (default `http://127.0.0.1:8080`):

```powershell
.\backend\hostelos_api.exe --setup-warden
.\backend\hostelos_api.exe
```

Available flags: `--data-dir <path>`, `--host <ip>` (default `127.0.0.1`), `--port <1-65535>` (default `8080`), `--origin <url>`, `--secure-cookies` (enable when terminating HTTPS), `--setup-warden`.

### Quick Automated Backend Build Helper (`build.ps1`)

From the repository root in Windows PowerShell (no hardcoded user paths; auto-detects `g++` from `PATH` or standard `MSYS2 UCRT64`):

```powershell
.\build.ps1 -Action all      # Build console, API, all 11 test suites, and run all tests
.\build.ps1 -Action console  # Build backend/hostelos.exe only
.\build.ps1 -Action api      # Build backend/hostelos_api.exe only
.\build.ps1 -Action tests    # Compile all 11 backend test executables
.\build.ps1 -Action test     # Run all 11 compiled backend test executables
```

### Production Deployment Security Requirements

For any deployment beyond localhost development:
- Terminate **HTTPS / TLS** at a reverse proxy (e.g., Nginx or Caddy), bind `hostelos_api` to `--host 127.0.0.1`, run with `--secure-cookies`, and configure exact HTTPS `--origin` allowlist values.
- Configure a **Content-Security-Policy (CSP)** header at the static frontend host / reverse proxy (deferred from v1.0.0 backend scope since the API returns JSON/CSV rather than HTML). Keep API responses' existing `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: same-origin`, and `Cache-Control: no-store` headers enabled.

### Build & Run the React Frontend (Development)

Requires **Node.js LTS** (`v26.15.1` verified, `npm 11.21.3`). First install dependencies cleanly from `frontend/`:

```powershell
cd frontend
npm.cmd install
```

*(In PowerShell with Restricted script execution policy, use `npm.cmd` rather than `npm`.)*

Start both the Crow backend (allowing Vite's dev origin `http://127.0.0.1:5173` / `http://localhost:5173`) and the Vite dev server in two separate terminals:

```powershell
# Terminal 1 (from repository root): start Crow API with Vite dev origins enabled
.\backend\hostelos_api.exe --origin http://127.0.0.1:5173 --origin http://localhost:5173

# Terminal 2 (from frontend/): start Vite React dev server (proxies /api -> 127.0.0.1:8080)
cd frontend
npm.cmd run dev
```

Open `http://127.0.0.1:5173` in your browser. Type-check and build production assets via:

```powershell
cd frontend
npm.cmd run typecheck
npm.cmd run build
# Or combined: npm.cmd run verify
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

# 11. Live Crow REST API Integration & Concurrency Tests (Auth/Cookies/CSRF/CORS, All Modules, Restarts)
g++ -std=c++17 -Wall -Wextra -DASIO_STANDALONE -D_WIN32_WINNT=0x0A00 -I backend -isystem backend/third_party/crow backend/security/PasswordHasher.cpp backend/storage/CsvUtils.cpp backend/storage/ComplaintRepository.cpp backend/storage/RoomRepository.cpp backend/storage/LeaveRepository.cpp backend/storage/MessRepository.cpp backend/storage/RouteRepository.cpp backend/storage/UserRepository.cpp backend/managers/ComplaintManager.cpp backend/managers/RoomManager.cpp backend/managers/LeaveManager.cpp backend/managers/MessManager.cpp backend/managers/RouteManager.cpp backend/managers/AuthManager.cpp backend/managers/AnalyticsManager.cpp backend/managers/HostelBackend.cpp backend/api/ApiHelpers.cpp backend/api/AuthMiddleware.cpp backend/api/ApiRoutes.cpp backend/tests/test_api_server.cpp -lcrypto -lws2_32 -lmswsock -o backend/tests/test_api_server.exe
.\backend\tests\test_api_server.exe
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
| **Dynamic Vector** | `backend/models/Room.h` | Stores `occupantIds` per room (`1–6` bed capacities on creation/updates) | `addOccupant()` O(k) due to duplicate search (`push_back` amortized O(1)); `removeOccupant()` O(k), where k = occupancy |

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

## Crow REST API Reference (`http://127.0.0.1:8080`)

All protected routes extract `hostelos_session` (`HttpOnly; SameSite=Lax`), enforce role and record ownership inside `HostelBackend`, and require `X-CSRF-Token` matching `hostelos_csrf` for state-changing requests (`POST`, `PUT`, `PATCH`, `DELETE`). Initial Warden bootstrap is restricted to local CLI (`--setup-warden`); `POST /api/auth/setup-warden` is intentionally disabled. See [docs/FRONTEND_API_GUIDE.md](docs/FRONTEND_API_GUIDE.md) for Vanilla JS `fetch` integration details.

- **System**: `GET /api/health` (Public health status, no sensitive details)
- **Auth & Users**: `POST /api/auth/register` (Public after CLI bootstrap), `POST /api/auth/login` (Public), `POST /api/auth/logout` (Auth+CSRF), `GET /api/me` (Auth), `PATCH /api/me` (Auth+CSRF), `POST /api/me/password` (Auth+CSRF), `GET /api/students` (Warden), `PATCH /api/students/:id/approval` (Warden+CSRF), `GET /api/users` (Warden, `PublicUserView`), `PATCH /api/users/:id/active` (Warden+CSRF), `POST /api/wardens` (Warden+CSRF)
- **Complaints**: `POST /api/complaints` (Student+CSRF), `GET /api/complaints` (Auth, role-filtered), `GET /api/complaints/prioritized` (Warden), `GET /api/complaints/:id` & `GET /api/complaints/:id/history` (Owner Student or Warden), `PATCH /api/complaints/:id/status` (Warden+CSRF), `PATCH /api/complaints/:id/priority` (Warden+CSRF), `POST /api/complaints/undo` (Warden+CSRF)
- **Rooms & Transfers**: `GET /api/blocks` (Warden), `POST /api/blocks` (Warden+CSRF), `PATCH /api/blocks/:id/node` & `/active` (Warden+CSRF), `GET /api/rooms` (Student sees `RoomAvailabilityView` without `occupantIds`; Warden sees occupants), `GET /api/rooms/my` (Student; includes `blockNodeId` for default navigation start), `POST /api/rooms` & `PATCH /api/rooms/:id` (Warden+CSRF), `POST /api/allocations`, `DELETE /api/allocations/:studentId`, `GET /api/allocations/history` (Warden), `GET /api/transfers` (Role-filtered), `POST /api/transfers` (Student+CSRF), `PATCH /api/transfers/:id/decision` (Warden+CSRF)
- **Mess Management**: `GET /api/mess/menu` (Auth), `PUT /api/mess/menu` & `PUT /api/mess/deadlines` (Warden+CSRF), `GET /api/mess/preferences` (Student), `PUT /api/mess/preferences`, `POST /api/mess/preferences/opt-out`, `DELETE /api/mess/preferences/opt-out` (Student+CSRF), `GET /api/mess/demand` & `GET /api/mess/counts` (`?format=json|csv`, Warden)
- **Leave Management**: `GET /api/leaves` (Role-filtered; Warden supports `?scope=pending|active|all`), `GET /api/leaves/:id` (Owner Student), `POST /api/leaves` (Student+CSRF), `PATCH /api/leaves/:id` & `DELETE /api/leaves/:id` (Owner Student+CSRF, Pending only), `PATCH /api/leaves/:id/decision` (Warden+CSRF)
- **Campus Routing (Read: Auth; Write & Complaint Route: Warden Only)**: `GET /api/campus` (Student/Warden read-only), `GET /api/routes?from=&to=` (Student/Warden read-only), `POST /api/campus/nodes`, `PATCH /api/campus/nodes/:id`, `DELETE /api/campus/nodes/:id`, `POST/PATCH/DELETE /api/campus/edges`, `GET /api/routes/complaint/:complaintId?from=` (Warden only)
- **Analytics & CSV Export (Warden Only)**: `GET /api/reports/overview`, `GET /api/reports/complaints`, `GET /api/reports/rooms`, `GET /api/reports/mess`, `GET /api/reports/leaves`, `GET /api/reports/export/:type` (`overview|complaints|rooms|mess|leaves`)

### Example Login + CSRF Authenticated Request

```json
// POST /api/auth/login -> 200 OK (+ Set-Cookie: hostelos_session=...; HttpOnly; SameSite=Lax, hostelos_csrf=...; SameSite=Lax)
// Request:  { "identifier": "WRD-101", "password": "<password>" }
// Response:
{
  "ok": true,
  "message": "Login successful.",
  "role": "Warden",
  "csrfToken": "a1b2c3...",
  "user": { "userId": "WRD-101", "name": "Dr. Warden", "role": "Warden", "approvalStatus": "Approved", "active": true }
}

// POST /api/blocks (Header: Cookie: hostelos_session=...; hostelos_csrf=... | X-CSRF-Token: a1b2c3...)
// Request:  { "name": "Block A" }
// Response (201 Created): { "ok": true, "message": "Hostel block created.", "blockId": "BLK-101" }
```

---

## Current Limitations

- **Single-process persistence only (not crash-atomic across multi-file CSVs)**: `HostelBackend` uses an in-process `std::recursive_mutex` to serialize multi-threaded Crow worker access within one running server process; multi-process concurrent writes are unsupported, and multi-file/cross-repository commits rely on staged backups and best-effort startup journal recovery rather than OS-level atomic transactions.
- **Legacy upgrade ID reconciliation**: When upgrading Day 5 data directories that lack `users.csv`/`students.csv`, `HostelBackend::initialize()` automatically scans `complaints.csv`, `complaint_history.csv`, `room_allocations.csv`, `room_transfers.csv`, `leave_requests.csv`, and `meal_preferences.csv` to reserve pre-existing `STU-*`/`WRD-*` identifiers and advance counters so new registrations never collide with or inherit historical records. Existing legacy student identities should be reconciled deliberately via verified onboarding/admin record import rather than automated ID matching.
- **API boundary & HTTP security**: `HostelBackend` omits raw manager accessors; Crow handlers authenticate via `HttpOnly` session cookies and bound `X-CSRF-Token` headers, reject untrusted `Origin` values, return `PublicUserView` without hashes, and require trusted local CLI setup (`--setup-warden`) before HTTP registration/login is active.
- Sessions are kept in memory (`AuthManager::activeSessions`) and expire across backend restarts (requiring users to log in again after server reboot).
- Leave Management tracks scheduled windows (`Pending`, `Approved`, `Rejected`, `Cancelled`) per PRD v2.0; physical gate check-out/check-in is out of scope.
- All major functional React + TypeScript frontend phases (Phases 1–3D) are complete; final project-wide QA and production deployment packaging remain.
- **Campus Navigation authorization**: Authenticated approved Students and Wardens have read-only access to `GET /api/campus` and `GET /api/routes`; all campus mutations (`POST/PATCH/DELETE /api/campus/nodes`, `/edges`) and complaint-specific routing (`GET /api/routes/complaint/:complaintId`) remain strictly Warden-only.
- `CampusNode` has no coordinates or active/inactive flag, and `CampusEdge` has no persistent blocked/reopened status flag in the current CSV schema; routes render as compact step-by-step text directions (no campus map or SVG schematic) and removing/re-adding an edge models pathway closure.
- `GET /api/mess/demand` calculates hostel-wide planned demand without hostel block filtering.
