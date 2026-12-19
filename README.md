<p align="left">
  <img src="./frontend/src/assets/hostelos-logo.svg" alt="HostelOS Logo" width="56" height="56" />
</p>

# HostelOS

**Smart Hostel Management**

HostelOS is a full-stack hostel management system built from scratch using **C++17**, **Object-Oriented Programming**, **custom Data Structures & Algorithms**, **CSV persistence**, a **Crow REST API**, and a **React + TypeScript + Vite** web interface. It streamlines hostel administration, maintenance triage, room allocation, meal planning, leave processing, and campus shortest-path routing for residential educational institutions.

---

## Problem Statement

Many college hostels still rely on disconnected paper registers, ad-hoc messaging groups, and manual spreadsheets to manage student rooms, complaints, mess headcounts, and leave requests. This leads to delayed handling of urgent safety hazards, room overbooking errors, unnecessary food preparation, lost leave applications, and poor visibility for wardens.

## Proposed Solution

HostelOS unifies daily hostel operations into a single role-based system with strict separation between **Student** and **Warden** workflows:

- Urgent electrical, plumbing, furniture, and cleaning complaints are automatically prioritized by severity rather than handled arbitrarily.
- Room allocations enforce `1–6` bed capacities, single active assignment per student, and privacy isolation.
- Expected meal counts combine default attendance, pre-cutoff opt-outs, and approved leave intervals without double-counting—helping reduce food wastage through better meal planning.
- Pending leave applications are reviewed fairly in FIFO submission order without losing queue position when edited.
- Weighted campus routing computes shortest walking distances between hostel blocks and campus locations using Dijkstra's algorithm.
- Warden-only analytics and CSV exports turn persisted operational records into structured summaries.

---

## Screenshots

*Captured from the running application using isolated demonstration data (no real personal information or passwords).*

| Login (Light Mode) | Student Dashboard |
|---|---|
| ![HostelOS Login](docs/screenshots/login-light.png) | ![Student Dashboard](docs/screenshots/student-dashboard.png) |

| Student Complaints | Student Mess Preferences |
|---|---|
| ![Student Complaints](docs/screenshots/student-complaints.png) | ![Student Mess Preferences](docs/screenshots/student-mess.png) |

| Student Campus Navigation | Dark Mode (Student Dashboard) |
|---|---|
| ![Student Campus Navigation](docs/screenshots/student-navigation.png) | ![Student Dark Mode](docs/screenshots/student-dark-mode.png) |

| Warden Overview | Warden Rooms & Transfers |
|---|---|
| ![Warden Overview](docs/screenshots/warden-overview.png) | ![Warden Rooms](docs/screenshots/warden-rooms.png) |

| Warden Complaints Queue | Warden Analytics & Reports |
|---|---|
| ![Warden Complaints](docs/screenshots/warden-complaints.png) | ![Warden Analytics](docs/screenshots/warden-analytics.png) |

<p align="center">
  <img src="docs/screenshots/student-mobile.png" alt="Student Dashboard Mobile Layout (390px)" width="260" />
</p>

---

## Key Features & Role Capabilities

### Student Portal
- **Self-Registration & Profile**: Register with roll number and optional preferred room; view profile, update display name, and change password.
- **Maintenance Complaints**: Submit issues under Electrical, Plumbing, Furniture, or Cleaning. Priority (`P1`–`P4`) and emergency safety flags are assigned strictly by the backend; view status updates, resolution notes, audit history, and safety instructions for urgent issues.
- **My Room & Transfers**: View active room assignment, browse available beds without seeing other students' identities, submit room transfer requests, and track transfer status/history.
- **Mess Preferences**: View the weekly menu and `Asia/Kolkata` (IST) deadlines, switch between Attending and Skipping before meal cutoffs, review approved-leave meal exclusions, and check preference history.
- **Leave Requests**: Apply for leave with separated `DD-MM-YYYY` and 12-hour `hh:mm AM/PM` IST inputs, edit or cancel pending applications (preserving original FIFO position), and track decisions.
- **Campus Navigation**: Read-only shortest-route finder defaulting to the student's linked hostel block location (editable), displaying total, segment, and cumulative distances.

### Warden Portal
- **Hostel Office Overview**: Live operational snapshot (pending registrations, active complaints, pending/active leaves, bed occupancy, and today's expected meals).
- **Students & Users**: Approve/reject student registrations (with optional paired room allocation and compensating rollback), activate/deactivate accounts safely, and create additional Warden accounts.
- **Complaints Queue**: Review urgent `P1`–`P3` tickets from the priority heap and routine `P4` tickets from the FIFO queue, start work, mark resolved with mandatory notes, override priority with mandatory reasons, view history, and undo eligible `Pending -> In Progress` changes.
- **Rooms & Transfers**: Manage hostel blocks (including campus location linking) and `1–6` bed rooms (single-field safe updates), allocate/vacate students, decide room transfers, and view allocation/transfer history.
- **Mess Operations**: Manage all 21 weekly meal slots, configure service and cutoff deadlines, inspect live vs. finalized expected meal counts (deduplicating opt-outs and approved leaves), and export finalized count CSVs.
- **Leave Review**: Process pending leaves in FIFO order, approve or reject (with mandatory rejection reasons), and inspect scheduled active, upcoming approved, and historical leaves.
- **Campus Routes**: Configure campus locations and weighted pathways, and calculate shortest walking routes between buildings.
- **Analytics & Reports**: Six live tabs (`Overview`, `Hostel Occupancy`, `Complaints`, `Mess`, `Leave`, `Reports & Export`) with reactive auto-filtering, lightweight theme-aware charts, `DD-MM-YYYY` date inputs, `6.19 hrs`-style average resolution times, max `366`-day mess range validation, and 5 authoritative CSV exports.

---

## Technology Stack

| Layer | Technologies |
|---|---|
| **Backend** | C++17, OOP, Custom DSA, OpenSSL 3 (`libcrypto` Argon2id & CSPRNG), Crow v1.3.5, Standalone Asio |
| **Persistence** | RFC-4180 UTF-8 CSV files with staged `.tmp`/`.bak` writes, commit journals, and formula-injection protection |
| **Frontend** | React 19, TypeScript, Vite 8, Tailwind CSS v4, React Router v7, Lucide React, Fetch API |
| **Testing & Tooling** | 11 C++ assertion/integration test suites, PowerShell build helper (`build.ps1`), Vite `tsc` & production build |

---

## System Architecture

```text
Browser (React + TypeScript + Vite)
        │  HTTP /api (Cookies + X-CSRF-Token)
        ▼
Crow REST API (backend/api/) — AuthMiddleware + ApiHelpers
        │
        ▼
HostelBackend Facade (std::recursive_mutex + Session Authz)
        │
        ├── Domain Managers (Auth, Complaint, Room, Mess, Leave, Route, Analytics)
        ├── Custom Data Structures (Heap, Hash Table, Queues, Stack, Graph/Dijkstra)
        ▼
CSV Repositories + CsvUtils (RFC-4180 + Commit Journals)
        │
        ▼
data/*.csv + settings.csv
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for detailed Mermaid architecture and sequence diagrams, OOP design, concurrency guarantees, and recovery mechanisms.

---

## Data Structures and Algorithms

| Data Structure | File | Primary Role | Key Time Complexities |
|---|---|---|---|
| **Binary Min-Heap** (`PriorityHeap`) | `backend/dsa/PriorityHeap.h` | Pending `P1`–`P3` complaint prioritization (FCFS tie-break) | `peek` $O(1)$, `pop` $O(\log n)$, `push`/`remove` $O(n)$, `getOrderedEntries` $O(n \log n)$ |
| **Hash Table** (`ComplaintHashTable`) | `backend/dsa/ComplaintHashTable.h` | Fast lookup & duplicate prevention across all modules | `insert`/`find`/`remove` $O(1)$ avg, $O(n)$ worst; dynamic rehash at load `> 0.75` |
| **FIFO Queue** (`RoutineQueue`) | `backend/dsa/RoutineQueue.h` | Routine `P4` pending complaints | `peek`/`dequeue` $O(1)$, `enqueue` $O(1)$ amort., `remove`/ordered insert $O(n)$ |
| **LIFO Stack** (`UndoStack`) | `backend/dsa/UndoStack.h` | Undo eligible `Pending -> In Progress` transitions | `push`/`pop`/`peek` $O(1)$, `invalidateComplaint` $O(n)$ |
| **Ordered FIFO Queue** (`PendingLeaveQueue`) | `backend/dsa/PendingLeaveQueue.h` | Fair pending leave review order across edits & restarts | `peekFront`/`dequeueFront` $O(1)$, `enqueue` $O(1)$ amort. / $O(n \log n)$ out-of-order |
| **Weighted Graph + Dijkstra** (`CampusGraph`) | `backend/dsa/CampusGraph.h` | Overflow-safe shortest campus routes | `addNode`/`hasNode` $O(1)$ avg, `shortestPath` $O((V + E) \log V)$ |

See [docs/DSA.md](docs/DSA.md) for complete implementation details, space complexities, and design rationale.

---

## Project Structure

```text
HostelOS/
  build.ps1                    # Automated Windows PowerShell build & test script
  CHANGELOG.md                 # Release notes (v1.0.0)
  README.md
  backend/
    api_server.cpp             # Crow HTTP server entry point (--setup-warden, --port, etc.)
    main.cpp                   # Independent console-based backend entry point
    User.h / Student.h / Warden.h / Complaint.h
    api/                       # ApiServer.h, ApiHelpers.*, AuthMiddleware.*, ApiRoutes.cpp
    dsa/                       # PriorityHeap, ComplaintHashTable, RoutineQueue, UndoStack, PendingLeaveQueue, CampusGraph
    managers/                  # Auth, Complaint, Room, Mess, Leave, Route, Analytics, HostelBackend
    models/                    # Domain & analytics DTO headers
    security/                  # OpenSSL Argon2id PasswordHasher
    storage/                   # CsvUtils + 6 module repositories
    tests/                     # 11 automated C++ test suites
    utils/                     # DisplayFormat.h (IST), ConsolePassword.h (echo suppression)
    third_party/crow/          # Crow v1.3.5 crow_all.h (gitignored, restorable)
  frontend/
    public/favicon.svg         # Finalized Home + Grid favicon
    src/
      assets/hostelos-logo.svg # Shared vector brand mark
      api/                     # Typed Fetch wrappers (client, auth, users, complaints, rooms, mess, leaves, campus, analytics)
      components/              # layout/, ui/ (incl. DateInput, HostelBrand), complaints/, campus/, analytics/
      context/                 # AuthContext, ThemeContext, ToastContext
      pages/                   # auth/, student/, warden/ (route-level code split)
      routes/                  # Role-based ProtectedRoute & PublicOnlyRoute
      types/                   # Shared API DTO definitions
      utils/                   # Centralized IST DD-MM-YYYY / hh:mm AM/PM formatters
  docs/
    ARCHITECTURE.md
    DSA.md
    FRONTEND_API_GUIDE.md
    GETTING_STARTED.md
    PRD.md
    screenshots/
  samples/                     # Fictional sample CSV fixtures
```

---

## Quick Start

For full setup, Crow installation, and troubleshooting, see [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md).

### Prerequisites
- MSYS2 UCRT64 `g++` (C++17), OpenSSL 3 (`libcrypto`), and standalone Asio
- Crow v1.3.5 (`crow_all.h`) placed in `backend/third_party/crow/`
- Node.js LTS & npm (`npm.cmd` in Windows PowerShell)

### Build Backend & Run All 11 Test Suites

```powershell
.\build.ps1 -Action all      # Build console, API, and all 11 tests, then run all tests
.\build.ps1 -Action console  # Build backend/hostelos.exe only
.\build.ps1 -Action api      # Build backend/hostelos_api.exe only
.\build.ps1 -Action tests    # Compile all 11 backend test executables
.\build.ps1 -Action test     # Run all 11 compiled backend test executables
```

### Install & Verify Frontend

```powershell
cd frontend
npm.cmd install
npm.cmd run verify           # Runs tsc --noEmit && tsc && vite build
```

*(Route-level code splitting keeps the initial JS entry bundle at `320.19 kB` / `99.41 kB` gzipped with zero Vite chunk-size warnings.)*

### Initial Setup & Run

```powershell
# 1. One-time trusted local Warden setup (required on clean installations)
.\backend\hostelos_api.exe --setup-warden

# 2. Terminal 1 — Start Crow REST API (default http://127.0.0.1:8080)
.\backend\hostelos_api.exe --origin http://127.0.0.1:5173 --origin http://localhost:5173

# 3. Terminal 2 — Start Vite React dev server (open http://127.0.0.1:5173)
cd frontend
npm.cmd run dev
```

*(Use `--data-dir backend/tests/tmp_local_demo` to keep testing separate from `data/`.)*

---

## Documentation

- [Getting Started Guide](docs/GETTING_STARTED.md) — installation, setup, startup, and troubleshooting
- [System Architecture](docs/ARCHITECTURE.md) — architecture diagrams, OOP model, persistence, and concurrency
- [Data Structures & Algorithms](docs/DSA.md) — implementations, workflows, and source-derived complexities
- [Frontend API Guide](docs/FRONTEND_API_GUIDE.md) — endpoints, cookies, CSRF, validation rules, and date formats
- [Changelog](CHANGELOG.md) — release notes for `v1.0.0`
- [Product Requirements Document (v2.0)](docs/PRD.md)

---

## Known Limitations

- **Single-Process CSV Persistence**: File locking is not performed across multiple OS processes. Only one `hostelos` or `hostelos_api` process should access a given data directory at a time. Multi-file/cross-repository commits rely on staged backups, journals, and compensating rollback rather than OS-level atomic database transactions.
- **In-Memory Sessions**: Authentication sessions live in memory (`AuthManager::activeSessions`). Restarting the backend invalidates active sessions and requires users to sign in again (persisted CSV records remain intact).
- **Production Security Requirements**: HostelOS defaults to localhost HTTP for development. Any network deployment requires HTTPS/TLS termination at a reverse proxy, `--secure-cookies`, exact HTTPS `--origin` allowlisting, and a **Content-Security-Policy (CSP)** header configured at the static frontend host or reverse proxy.
- **Windows-Focused Verification**: Build scripts, OpenSSL/Crow linkage, and runtime testing were executed on Windows (MSYS2 UCRT64). POSIX compatibility code paths (`gmtime_r`, `termios`) are implemented in source but have not been runtime-tested on Linux/macOS.
- **Mess & Analytics Scope**: Mess demand reports calculate *expected* meal demand to assist planning and reduce food wastage—they do not measure actual food consumption, wastage weight, cost savings, or automatic buffer meals. Complaint and leave report endpoints return aggregated cohort summaries rather than daily trend time-series.
- **Campus Pathway Schema**: `CampusEdge` has no separate blocked/reopened flag in CSV storage; pathway closures are modeled by removing and re-adding edges.

---

## Future Improvements

- Optional migration path from CSV persistence to an embedded SQLite database for multi-process atomic transactions and indexed time-series queries.
- Persistent session store so active logins survive backend restarts.
- Daily trend time-series endpoints for complaint and leave analytics.
- Native Linux/macOS CI build and test verification alongside Windows.
- Automated Playwright end-to-end UI regression tests and deployment containerization.

---

## Author

Developed as an independent academic engineering project.  
Repository: [https://github.com/rajharshit1807-stack/HostelOS](https://github.com/rajharshit1807-stack/HostelOS)
