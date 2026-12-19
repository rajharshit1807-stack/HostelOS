# HostelOS — System Architecture

This document describes the actual v1.0.0 architecture of HostelOS as implemented in the repository.

---

## 1. High-Level Architecture

HostelOS follows a layered, single-process client-server architecture:

1. **Web Frontend (`frontend/`)** — React 19, TypeScript, Vite 8, Tailwind CSS v4, and React Router v7 with route-level code splitting (`React.lazy` + `Suspense`). Communicates over JSON/CSV via the Fetch API (`credentials: "include"`), proxied through `/api` to `127.0.0.1:8080` in development.
2. **HTTP API Layer (`backend/api/`)** — Crow v1.3.5 (with standalone Asio) exposing REST endpoints, `AuthMiddleware` (session cookies, CSRF, CORS origin allowlisting), and `ApiHelpers` (strict JSON/query validation and hash-free JSON serialization).
3. **Application Facade (`HostelBackend`)** — Single authorized entry point unifying all 7 domain modules. Shared by both the Crow REST API (`api_server.cpp`) and the console application (`main.cpp`). Serializes in-process multi-threaded calls with `std::recursive_mutex`.
4. **Domain Managers & DSA (`backend/managers/`, `backend/dsa/`)** — Encapsulate business rules, role/ownership enforcement, cross-module coordination, and active custom data structures.
5. **Repositories & CSV Persistence (`backend/storage/`)** — RFC-4180 UTF-8 CSV readers/writers using staged `.tmp`/`.bak` writes, per-module commit journals, and repository-scoped `settings.csv.<tag>` backups for single-process crash recovery.

```mermaid
flowchart TB
    Browser["Browser (React + TypeScript + Vite)"]
    Console["Console CLI (backend/main.cpp)"]

    subgraph API["HTTP Layer (backend/api/)"]
        Server["HostelApiServer (Crow v1.3.5)"]
        Mid["AuthMiddleware (Cookies, CSRF, CORS)"]
        Helpers["ApiHelpers (Validation, JSON/CSV DTOs)"]
    end

    Facade["HostelBackend (std::recursive_mutex + Session Authz)"]

    subgraph Managers["Domain Managers (backend/managers/)"]
        AuthM["AuthManager"]
        CmpM["ComplaintManager"]
        RoomM["RoomManager"]
        MessM["MessManager"]
        LeaveM["LeaveManager"]
        RouteM["RouteManager"]
        AnalM["AnalyticsManager (Read-Only)"]
    end

    subgraph DSA["Data Structures (backend/dsa/)"]
        Heap["PriorityHeap"]
        Hash["ComplaintHashTable"]
        RQueue["RoutineQueue"]
        UStack["UndoStack"]
        LQueue["PendingLeaveQueue"]
        Graph["CampusGraph (Dijkstra)"]
    end

    subgraph Storage["CSV Repositories (backend/storage/)"]
        Repos["User / Complaint / Room / Mess / Leave / Route Repos"]
        Csv["CsvUtils (RFC-4180 + Journals + Formula Escape)"]
    end

    Data[("data/*.csv + settings.csv + commit journals")]

    Browser -- "HTTP /api (Cookies + X-CSRF-Token)" --> Server
    Server --> Mid
    Server --> Helpers
    Mid --> Facade
    Helpers --> Facade
    Console --> Facade

    Facade --> AuthM
    Facade --> CmpM
    Facade --> RoomM
    Facade --> MessM
    Facade --> LeaveM
    Facade --> RouteM
    Facade --> AnalM

    AuthM --> Hash
    CmpM --> Heap
    CmpM --> Hash
    CmpM --> RQueue
    CmpM --> UStack
    RoomM --> Hash
    MessM --> Hash
    LeaveM --> Hash
    LeaveM --> LQueue
    RouteM --> Graph
    RouteM --> Hash

    AuthM --> Repos
    CmpM --> Repos
    RoomM --> Repos
    MessM --> Repos
    LeaveM --> Repos
    RouteM --> Repos
    Repos --> Csv
    Csv --> Data
```

---

## 2. Authenticated Request & Persistence Flow

```mermaid
sequenceDiagram
    participant UI as React Frontend
    participant API as Crow Route Handler
    participant MW as AuthMiddleware
    participant BE as HostelBackend
    participant MGR as Domain Manager
    participant REPO as CSV Repository

    UI->>API: POST /api/complaints (Cookie + X-CSRF-Token)
    API->>MW: authenticate(req, "Student", requireCsrf=true)
    MW->>MW: Validate Origin allowlist
    MW->>BE: validateSession(sessionToken, now)
    BE-->>MW: AuthSession (role=Student, active & approved)
    MW->>MW: Constant-time CSRF check (CRYPTO_memcmp)
    MW-->>API: Authenticated session
    API->>API: Parse & strictly validate JSON body
    API->>BE: submitComplaint(token, category, issue, description, now)
    Note over BE: Acquires std::recursive_mutex
    BE->>MGR: Validate active room + rule-based priority
    MGR->>REPO: Staged write (.tmp -> .bak -> journal -> promote)
    REPO-->>MGR: Persisted
    MGR-->>BE: complaintId + updated DSA indices
    BE-->>API: BackendStatus (201 Created)
    API-->>UI: JSON response (Cache-Control: no-store)
```

---

## 3. OOP Model & Module Responsibilities

### User Inheritance Hierarchy
- `User` (`backend/User.h`) — Base class encapsulating immutable `userId`, `name`, and `role`.
- `Student` (`backend/Student.h`) — Derived class representing a resident student (`roomNumber`).
- `Warden` (`backend/Warden.h`) — Derived class representing hostel administration (`hostelBlock`).
- Only `Student` and `Warden` roles exist; there is no `MaintenanceStaff` or `Chief Warden` role.

### Domain Managers & Repositories

| Module | Manager | Repository | Primary CSV Files | Journal |
|---|---|---|---|---|
| **Auth & Users** | `AuthManager` | `UserRepository` | `users.csv`, `students.csv` | `.user_commit_journal` |
| **Complaints** | `ComplaintManager` | `ComplaintRepository` | `complaints.csv`, `complaint_history.csv` | `.commit_journal` |
| **Rooms & Transfers** | `RoomManager` | `RoomRepository` | `hostel_blocks.csv`, `rooms.csv`, `room_allocations.csv`, `room_transfers.csv` | `.room_commit_journal` |
| **Mess Management** | `MessManager` | `MessRepository` | `mess_menu.csv`, `meal_deadlines.csv`, `meal_preferences.csv`, `meal_counts.csv` | `.mess_commit_journal` |
| **Leave Management** | `LeaveManager` | `LeaveRepository` | `leave_requests.csv` | `.leave_commit_journal` |
| **Campus Routing** | `RouteManager` | `RouteRepository` | `campus_nodes.csv`, `campus_edges.csv` | `.route_commit_journal` |
| **Analytics & Reports** | `AnalyticsManager` | *(read-only across managers)* | None | None |

All repositories share `settings.csv` for ID counters and system flags (`authBootstrapped`, `messInitializedAt`, `messFinalizedAt`). Each repository writes to scoped temporary/backup files (`settings.csv.<tag>.tmp` / `.bak`) and rejects writes while another repository has an unresolved commit journal.

---

## 4. Cross-Module Data Flows

- **Student Approval + Room Allocation**: `HostelBackend::reviewStudentRegistration()` coordinates `AuthManager` approval and optional `RoomManager` bed allocation with compensating rollback if allocation fails.
- **Complaint Registration**: Verifies the student is approved, active, and holds an active room allocation via `RoomManager`; snapshots the room label onto the complaint record (`complaints.csv`).
- **Room Vacate**: Terminates the active allocation and automatically closes any pending room transfer requests for that student so stale requests cannot remain queued.
- **Mess Eligibility & Missed-Cutoff Finalization**: Cross-references historical `RoomAllocation` windows (`startAt`–`endAt`), approved `LeaveRequest` intervals (`departureAt <= serviceAt < returnAt`), and `MealPreference` opt-outs recorded before `cutoffAt`. Students matching both opt-out and leave are deduplicated so counts never double-subtract.
- **Student Campus Navigation**: `GET /api/rooms/my` returns `blockNodeId` resolved from the student's active room's parent `HostelBlock`. Read-only `GET /api/campus` and `GET /api/routes` run Dijkstra in C++; graph mutations and complaint-specific routing remain strictly Warden-only.
- **Analytics & Exports**: `AnalyticsManager` computes read-only summaries from live manager records with safe `N/A` handling when denominators are zero. CSV exports use `CsvUtils::serializeExportRow()` to neutralize spreadsheet formula injection.

---

## 5. Authentication, Authorization & Security Boundaries

- **Password Hashing (`backend/security/PasswordHasher.cpp`)**: OpenSSL 3.6.3 `EVP_KDF` **Argon2id** (`m >= 19 MiB`, `t = 3`, `p = 1`, 16-byte CSPRNG salt, 32-byte derived hash, PHC encoding, `CRYPTO_memcmp` constant-time verification, `OPENSSL_cleanse` on password/derived buffers). No plaintext storage or weak fallback.
- **CLI Password Entry (`backend/utils/ConsolePassword.h`)**: Suppresses terminal echo (`SetConsoleMode` on Windows, `termios` on POSIX) with an RAII guard restoring terminal mode even on failure/EOF, preserving exact whitespace.
- **First-Time Warden Setup**: Restricted strictly to local CLI (`hostelos_api.exe --setup-warden` or `hostelos.exe`) when `authBootstrapped` is unset. HTTP bootstrap is intentionally disabled, and student registration is blocked until initial Warden setup succeeds.
- **Sessions & CSRF**: In-memory CSPRNG hex tokens in `AuthManager::activeSessions` (expired sessions pruned automatically). HTTP cookies use `HttpOnly; SameSite=Lax` (plus `; Secure` with `--secure-cookies`). State-changing requests require `X-CSRF-Token` matching both cookie and server-side `csrfBySession` (`CRYPTO_memcmp`). Orphaned CSRF entries for expired sessions are pruned during token issuance without holding `csrfMutex` across `HostelBackend::validateSession()`.
- **Origin & Security Headers**: Strict CORS allowlist (no wildcard `*`); `ApiServer.h` attaches `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, and `Referrer-Policy: same-origin` to responses, plus `Cache-Control: no-store` on JSON and CSV responses.
- **Login Throttling**: Failed attempts are tracked per canonical user account across `userId`, `studentId`, and `rollNumber` so switching identifiers cannot bypass lockout; unknown-identifier tracking is bounded (`MAX_UNKNOWN_THROTTLE_ENTRIES`).

---

## 6. Concurrency & Persistence Recovery

- **In-Process Thread Safety**: Crow worker threads execute concurrently. `HostelBackend` serializes manager operations with `std::recursive_mutex`. `AuthMiddleware::csrfBySession` is guarded by its own `std::mutex`, with lock-ordering discipline (never calling `HostelBackend` while holding `csrfMutex`) to avoid deadlocks. `CsvUtils::formatIsoUtc()` uses stack-allocated `std::tm` with `gmtime_s` / `gmtime_r`.
- **Single-Process Limitation**: File locking is not performed across multiple OS processes. Only one `hostelos` or `hostelos_api` process should write to a given `--data-dir` at a time.
- **Staged Commit & Startup Recovery**: Writes stage `.tmp` files, preserve `.bak` copies, record a module commit journal, promote files, and clear the journal. On startup, repositories detect and replay/recover unresolved journals and reject corrupted/malformed backups instead of silently overwriting data.
- **Cross-Repository Operations**: Multi-repository operations (e.g., student approval paired with room allocation) use compensating rollback rather than OS-level atomic multi-file transactions.

---

## 7. Frontend Architecture

- **Routing & Code Splitting**: `frontend/src/App.tsx` defines role-protected routes (`ProtectedRoute`, `PublicOnlyRoute`) and loads operational pages lazily with `React.lazy()` and `Suspense`, keeping the initial JS entry bundle at `320.19 kB` (`99.41 kB` gzipped) and preventing Students from downloading Warden analytics/admin code.
- **API Client (`frontend/src/api/client.ts`)**: Central `apiFetch` and `apiDownloadCsv` wrappers handle `credentials: "include"`, automatic `X-CSRF-Token` headers, `401` session expiration redirection, and friendly network error copy.
- **Theme System (`frontend/src/context/ThemeContext.tsx`, `frontend/src/index.css`)**: Independent `localStorage` theme keys per portal (`public`, `student`, `warden`), light mode default on first visit, pre-hydration script in `index.html` to prevent theme flashing, and centralized CSS custom properties.
- **Date/Time Presentation (`frontend/src/utils/format.ts`, `frontend/src/components/ui/DateInput.tsx`)**: All visible dates and times format deterministically in `Asia/Kolkata` (IST) as `DD-MM-YYYY`, `hh:mm AM/PM`, `DD-MM-YYYY, hh:mm AM/PM`, and `DD-MM-YYYY to DD-MM-YYYY`. `DateInput` accepts and displays `DD-MM-YYYY` regardless of browser locale while emitting canonical `YYYY-MM-DD`.
