# Changelog

All notable changes to **HostelOS** are documented in this file.

## [1.0.0] — 2026-12-19

Initial release of **HostelOS — Smart Hostel Management**, built with C++17, OOP, custom Data Structures & Algorithms, CSV persistence, a Crow REST API, and a React + TypeScript + Vite web interface.

### Core Modules
- **Authentication & User Management**: Student self-registration with optional preferred room, Warden approval/rejection with optional paired room allocation and compensating rollback, account activation/deactivation with safety guards (last active Warden & active room allocation protection), profile name edits, password changes, and trusted local CLI first-time Warden setup (`--setup-warden`).
- **Complaint Management**: Rule-based automatic prioritization (`P1`–`P4`), backend-enforced emergency safety hazard locking (no student priority/hazard overrides), expanded Furniture and residential Cleaning issue lists (with `Hazardous waste` removed), three-stage lifecycle (`Pending` → `In Progress` → `Resolved`), role-specific safety instructions, priority overrides with mandatory reasons, immutable history audit log, and stack-based `Pending -> In Progress` undo.
- **Room Management**: Hostel blocks linked to campus nodes, dynamic `1–6` bed room capacities, single-field `PATCH /api/rooms/:id` safety, active occupancy reconstruction from allocation history, overbooking prevention, student privacy isolation (no occupant IDs exposed to students), transfer request workflow with auto-closure on room vacate, and full allocation/transfer history.
- **Mess Management**: Weekly 21-slot Indian hostel menu management, configurable `Asia/Kolkata` (IST) service and cutoff deadlines, default-attendance opt-out/restore workflow, deduplicated exclusion of approved leaves (`departureAt <= serviceAt < returnAt`), historical missed-cutoff finalization reconstructed as of cutoff time, and expected meal demand planning (never claims actual food consumption or wastage quantities).
- **Leave Management**: Scheduled leave requests (`Pending`, `Approved`, `Rejected`, `Cancelled`), interval overlap validation, separated `DD-MM-YYYY` + 12-hour `hh:mm AM/PM` IST inputs, student editing/cancellation of pending requests preserving original FIFO position, and Warden approval/rejection with mandatory rejection reasons.
- **Campus Navigation**: Weighted undirected campus graph with overflow-safe Dijkstra shortest-path routing. Read-only access for authenticated Students (defaulting start location to linked hostel block via `blockNodeId`) and Wardens; graph management and complaint-specific routing remain strictly Warden-only. Compact step-by-step route card displaying total, segment, and cumulative distances (no schematic map, walking-time estimates, or visible node IDs).
- **Analytics & Reports (Warden Only)**: Live tabs for Overview, Hostel Occupancy (including block-wise breakdown), Complaints (3 balanced summary cards with Average Resolution Time in hours), Mess (daily/weekly trends, max 366-day range), Leave (separating current vs upcoming approved leave), and authoritative CSV exports for all 5 reports with reactive auto-filtering.

### Data Structures & Algorithms
- Custom `PriorityHeap` (binary min-heap), `ComplaintHashTable` (separate chaining with dynamic rehashing), `RoutineQueue` (circular-buffer FIFO), `UndoStack` (LIFO), `PendingLeaveQueue` (ordered circular-buffer FIFO), and `CampusGraph` (adjacency list + overflow-safe Dijkstra).

### Security & Reliability
- OpenSSL 3.6.3 `EVP_KDF` **Argon2id** password hashing (`m >= 19 MiB`, `t = 3`, `p = 1`), constant-time `CRYPTO_memcmp`, and `OPENSSL_cleanse`.
- `HttpOnly; SameSite=Lax` session cookies (`; Secure` option for HTTPS), server-bound CSRF validation with automatic expired-token pruning (`M-2`), strict CORS allowlisting, security headers (`nosniff`, `DENY`, `same-origin`, `no-store`), canonical account-level login throttling, exact password whitespace preservation, and echo-suppressed CLI password entry (`ConsolePassword.h`).
- Thread-safe `CsvUtils::formatIsoUtc` using `gmtime_s`/`gmtime_r` (`H-1`), shared query validation across JSON analytics and CSV export endpoints (`M-1`), RFC-4180 CSV persistence with staged `.tmp`/`.bak` writes, commit journals, and formula-injection neutralization.

### Frontend, Performance & Build
- React 19, TypeScript, Vite 8, Tailwind CSS v4, React Router v7 with finalized **Home + Grid** SVG logo and branding, light-mode default with independent per-portal dark mode, sticky desktop sidebar, standardized `DD-MM-YYYY` / `hh:mm AM/PM` IST formatting (`DateInput`), and verified responsive layout across `360px`–`1440px`.
- Route-level code splitting (`React.lazy` + `Suspense`) reducing initial JS entry bundle from `504.57 kB` (`135.03 kB` gzip) to **`320.19 kB`** (`99.41 kB` gzip, `-36.5%`) with zero Vite chunk-size warnings.
- Automated Windows PowerShell build helper (`build.ps1`), frontend `typecheck` and `verify` npm scripts, and **11 passing C++ backend automated test suites**.
