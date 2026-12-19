# HostelOS — Frontend API Integration Guide

This reference documents how the **React + TypeScript + Vite** frontend (`frontend/src/api/`) communicates with the HostelOS Crow HTTP/JSON REST API (`hostelos_api.exe`, default `http://127.0.0.1:8080`).

---

## 1. Origin, Cookies & CSRF Security Flow

1. **Same-Origin / Trusted Origin**:
   - The server defaults to `http://127.0.0.1:8080` and allows only configured trusted origins (`--origin`), **never** wildcard `*`.
   - In development, Vite proxies `/api` requests to `http://127.0.0.1:8080`. Always pass `credentials: "include"` in `fetch(...)` so cookies attach properly.
2. **Cookies Set by `POST /api/auth/login`**:
   - `hostelos_session`: **`HttpOnly; SameSite=Lax`** (`; Secure` when `--secure-cookies` is enabled). JavaScript never reads this token.
   - `hostelos_csrf`: **`SameSite=Lax`** double-submit token (also returned in login JSON as `csrfToken`).
3. **CSRF Requirement for State-Changing Requests**:
   - Every authenticated `POST`, `PUT`, `PATCH`, and `DELETE` request **must** send header `X-CSRF-Token: <csrfToken>`.
   - `AuthMiddleware` verifies `X-CSRF-Token` against both the cookie and the server-side `csrfBySession` map in constant time (`CRYPTO_memcmp`). Orphaned CSRF entries for expired sessions are pruned automatically during token issuance.
4. **Security & Cache Headers**:
   - Responses include `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, and `Referrer-Policy: same-origin` (set in `backend/api/ApiServer.h`), plus `Cache-Control: no-store` on JSON and CSV responses.
5. **Error Envelope**:
   ```json
   {
     "ok": false,
     "code": "FORBIDDEN",
     "error": "Forbidden: requires Warden role."
   }
   ```
   - `400` — validation error, malformed JSON, reversed date range, or invalid state transition
   - `401` — unauthenticated or expired session (redirect to `/login`)
   - `403` — insufficient role, ownership violation, Pending/Rejected/inactive account, untrusted `Origin`, or invalid/missing CSRF token
   - `404` — missing resource or unknown route
   - `405` — unsupported HTTP method
   - `409` — duplicate record, overlapping leave, or full-room bed conflict
   - `413` — JSON body exceeds 64 KiB
   - `429` — account login rate-limit cooldown active
   - `500` — CSV storage/recovery failure

---

## 2. Shared Frontend Client (`frontend/src/api/client.ts`)

- `apiFetch<T>(path, options)` wraps `fetch` with `credentials: "include"`, automatic `X-CSRF-Token` header attachment on state-changing requests, `401` session expiration handling, typed `ApiError` throwing, and friendly network error text (`"Unable to connect to the HostelOS server. Please try again."`).
- `apiDownloadCsv(path, fallbackFilename)` fetches `text/csv` responses and triggers a browser file download.
- No passwords, session tokens, or CSRF tokens are stored in `localStorage` or `sessionStorage`. Only per-portal light/dark theme preferences are persisted in `localStorage`.

---

## 3. Startup & Role Routing Rules

1. Call `GET /api/health` (public, no auth required):
   - If `requiresCliSetup === true`, show a setup notice explaining that first-time Warden creation must be run locally via `hostelos_api.exe --setup-warden` (or `hostelos.exe`). HTTP bootstrap is intentionally disabled.
2. Hydrate session via `GET /api/me`:
   - `401` → route to `/login` or `/register`.
   - `200` → inspect `data.user.role` (`"Student"` or `"Warden"`) and route to `/student/dashboard` or `/warden/overview`.
   - Never treat client-side storage as authorization truth; backend authorization is always authoritative.

---

## 4. Standardized Presentation Date & Time Format

Internal API payloads and CSV storage keep canonical ISO-8601 (`YYYY-MM-DD`, `YYYY-MM-DDTHH:MM:SSZ`) and Unix epoch seconds. All user-facing presentation uses `frontend/src/utils/format.ts` (and `backend/utils/DisplayFormat.h` for console output) in **`Asia/Kolkata` (IST)**:

- **Date**: `DD-MM-YYYY` (e.g., `19-12-2026`)
- **Time**: `hh:mm AM/PM` (e.g., `06:00 PM`, two-digit hour, uppercase `AM`/`PM`)
- **Date & Time**: `DD-MM-YYYY, hh:mm AM/PM` (e.g., `19-12-2026, 06:00 PM`)
- **Date Range**: `DD-MM-YYYY to DD-MM-YYYY`
- **Date Inputs**: Always use `DateInput` (`frontend/src/components/ui/DateInput.tsx`), which displays and validates `DD-MM-YYYY` regardless of browser locale while emitting canonical `YYYY-MM-DD`.

---

## 5. Endpoint Reference

### System
- `GET /api/health` *(Public)* → `{ ok, status, service, bootstrapped, requiresCliSetup }`.

### Authentication, Profile & Users
- Passwords are validated and verified literally without trimming leading or trailing spaces (whitespace-only passwords remain rejected).
- `POST /api/auth/register` *(Public after CLI bootstrap)* — `{ name, rollNumber, password, preferredRoomId? }` → `201` (`approvalStatus: "Pending"`).
- `POST /api/auth/login` *(Public)* — `{ identifier, password }` → `200 { role, csrfToken, expiresAtUtc, user, student? }` (`user` is hash-free `PublicUserView`).
- `POST /api/auth/logout` *(Auth + CSRF)* → `200`, clears cookies.
- `GET /api/me` *(Auth)* → `{ user, hasStudent, student? }`.
- `PATCH /api/me` *(Auth + CSRF)* — `{ name }`.
- `POST /api/me/password` *(Auth + CSRF)* — `{ currentPassword, newPassword }`.
- `GET /api/students?status=pending|all` *(Warden)*.
- `PATCH /api/students/:studentId/approval` *(Warden + CSRF)* — `{ approve: boolean, allocateRoomId?: string }` (paired approval + allocation rolls back on failure).
- `GET /api/users` *(Warden)* → `PublicUserView[]` (no password hashes).
- `PATCH /api/users/:userId/active` *(Warden + CSRF)* — `{ active: boolean }` (blocks deactivating last active Warden or student with active allocation).
- `POST /api/wardens` *(Warden + CSRF)* — `{ name, password }`.

### Complaints
- `POST /api/complaints` *(Student + CSRF, active room required)* — `{ category, issue, description }`. Sending `safetyHazard` or `priority` returns `400` so urgency remains backend-controlled.
  - Predefined emergencies (`Short circuit`, `Exposed live wire`, `Severe flooding`) auto-assign `P1` and `safetyHazard: true`.
  - Categories: `Electrical`, `Plumbing`, `Furniture`, `Cleaning`. (`Hazardous waste` is removed and rejected with `400`.)
  - Unrecognized/custom issues (e.g., `Other furniture issue`, `Other cleaning issue`) receive provisional `P3` with `needsWardenReview: true`.
  - Role-specific `safetyInstructions` are returned for `safetyHazard` or `P1` complaints.
- `GET /api/complaints?category=&priority=&status=&deadlineState=` *(Student: own; Warden: all filtered)*.
- `GET /api/complaints/prioritized` *(Warden)* → `{ pending, inProgress }`.
- `GET /api/complaints/:id` & `GET /api/complaints/:id/history` *(Student: own; Warden: any)*.
- `PATCH /api/complaints/:id/status` *(Warden + CSRF)* — `{ status: "In Progress"|"Resolved", resolutionNotes? }` (`resolutionNotes` required when resolving).
- `PATCH /api/complaints/:id/priority` *(Warden + CSRF)* — `{ priority: "P1"|"P2"|"P3"|"P4", reason }` (active safety hazards cannot be downgraded from `P1`; resolved complaints cannot change priority).
- `POST /api/complaints/undo` *(Warden + CSRF)* — `{ reason }` (reverses most recent eligible `Pending -> In Progress` transition).

### Rooms & Transfers
- `GET /api/rooms?onlyAvailable=&block=&roomNumber=&minCapacity=` *(Student sees `RoomAvailabilityView` without `occupantIds`; Warden sees `occupantIds`)*.
- `GET /api/rooms/my` *(Student)* → `{ hasRoom, roomDisplay, roomId, blockNodeId, allocations, transfers }`. `blockNodeId` is empty if unallocated or unlinked.
- `GET /api/blocks`, `POST /api/blocks`, `PATCH /api/blocks/:id/node`, `PATCH /api/blocks/:id/active` *(Warden)*.
- `POST /api/rooms` *(Warden + CSRF)* — `{ blockId, roomNumber, capacity }` (`capacity` integer `1..6`).
- `PATCH /api/rooms/:id` *(Warden + CSRF)* — requires **exactly one** editable field per request (`{ capacity }` in `1..6` and `>= occupiedCount`, OR `{ roomNumber }`, OR `{ active }`; returns `400` if `0` or `>1` fields supplied).
- `POST /api/allocations` (`{ studentId, roomId }`), `DELETE /api/allocations/:studentId`, `GET /api/allocations/history` *(Warden)*.
- `GET /api/transfers?status=pending|all` *(Student: own; Warden: pending or all)*.
- `POST /api/transfers` *(Student + CSRF)* — `{ toRoomId, reason }`.
- `PATCH /api/transfers/:id/decision` *(Warden + CSRF)* — `{ approve, note? }` (`note` required when rejecting).

### Mess Management
- `GET /api/mess/menu?weekday=` *(Auth)* → `{ timezone: "Asia/Kolkata", timezoneOffsetMinutes: 330, menu, deadlines }`.
- `PUT /api/mess/menu` *(Warden + CSRF)* — `{ weekday, meal, menuText, enabled }`.
- `PUT /api/mess/deadlines` *(Warden + CSRF)* — `{ meal, cutoffTime, dayOffset, serviceTime }` (`dayOffset`: `-1` previous day or `0` same day; cutoff strictly precedes service time).
- `GET /api/mess/preferences` *(Student)* → own `MealPreference[]`.
- `PUT /api/mess/preferences` *(Student + CSRF)* — `{ mealDate: "YYYY-MM-DD", meal, attending: boolean }`.
  - Also available: `POST /api/mess/preferences/opt-out` and `DELETE /api/mess/preferences/opt-out`.
- `GET /api/mess/demand?date=YYYY-MM-DD&meal=Breakfast|Lunch|Dinner` *(Warden)* → expected planned demand breakdown (no hostel block filtering; never represents actual food consumption).
- `GET /api/mess/counts?fromDate=&toDate=&meal=&format=json|csv` *(Warden)*.

### Leave Management
- `GET /api/leaves?scope=pending|active|all&status=&fromAt=&toAt=` *(Student: own; Warden: role-filtered)*.
- `GET /api/leaves/:id` *(Student: own)*.
- `POST /api/leaves` *(Student + CSRF)* — `{ departureAt, returnAt, reason }` (epoch seconds or ISO-8601 UTC `YYYY-MM-DDTHH:MM:SSZ`).
- `PATCH /api/leaves/:id` *(Student + CSRF)* — `{ departureAt, returnAt, reason }` (`Pending` only; preserves `createdAt` & FIFO position).
- `DELETE /api/leaves/:id` *(Student + CSRF)* — cancels `Pending` leave.
- `PATCH /api/leaves/:id/decision` *(Warden + CSRF)* — `{ approve: boolean, note }` (`note` required when rejecting).

### Campus Route Optimization
- `GET /api/campus` *(Authenticated Student or Warden)* → `{ nodes, edges }` (read-only navigation data; no private student or complaint data).
- `GET /api/routes?from=<nodeId>&to=<nodeId>` *(Authenticated Student or Warden)* → `{ route: { reachable, totalDistanceMetres, path } }`.
- `POST /api/campus/nodes`, `PATCH /api/campus/nodes/:id`, `DELETE /api/campus/nodes/:id` *(Warden + CSRF)*.
- `POST /api/campus/edges`, `PATCH /api/campus/edges`, `DELETE /api/campus/edges` *(Warden + CSRF)*.
- `GET /api/routes/complaint/:complaintId?from=<nodeId>` *(Warden only — retained on backend API; not exposed in the Warden UI)*.

### Analytics & CSV Exports (Warden Only)
JSON and CSV endpoints share identical query validation (`400` on malformed timestamps, reversed ranges `fromAt > toAt`, invalid `category`, invalid `priority`, or Mess range missing/inverted/`> 366` inclusive days). Always display `*Display` / `"N/A"` when `*Percent === null` or `has* === false`.

- `GET /api/reports/overview`
- `GET /api/reports/complaints?fromAt=&toAt=&category=&priority=&block=` *(aggregated cohort counts; no daily trend series; UI displays `meanResolutionMinutes / 60` in hours and omits On-Time SLA Compliance card while preserving internal API/CSV fields)*
- `GET /api/reports/rooms` *(overall counts; block-wise occupancy is composed client-side from `GET /api/blocks` + `GET /api/rooms`)*
- `GET /api/reports/mess?fromDate=YYYY-MM-DD&toDate=YYYY-MM-DD` *(required, max `366` inclusive days)*
- `GET /api/reports/leaves?fromAt=&toAt=` *(aggregated counts; no daily trend series)*
- `GET /api/reports/export/:type` (`type` in `overview|complaints|rooms|mess|leaves`) → `200 text/csv` attachment with spreadsheet formula-injection protection. Machine-readable CSV exports preserve canonical backend `YYYY-MM-DD` / ISO UTC columns.
