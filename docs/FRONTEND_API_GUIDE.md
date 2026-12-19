# HostelOS — Frontend API Integration Guide

This reference documents how the Vanilla HTML/CSS/JavaScript frontend communicates with the HostelOS Crow HTTP/JSON REST API (`hostelos_api.exe`, default `http://127.0.0.1:8080`).

---

## 1. Origin, Cookies & CSRF Security Flow

1. **Same-Origin / Trusted Origin**:
   - The server defaults to `http://127.0.0.1:8080` and allows only configured trusted localhost origins (`--origin`), **not** wildcard `*`.
   - Always send requests with `credentials: "include"` in `fetch(...)` so the browser automatically attaches cookies.
2. **Cookies Set by `POST /api/auth/login`**:
   - `hostelos_session`: **`HttpOnly; SameSite=Lax`** (`; Secure` when `--secure-cookies` / HTTPS is enabled). JavaScript cannot and should never read this token.
   - `hostelos_csrf`: **`SameSite=Lax`** double-submit token (also returned in the login JSON response as `csrfToken`).
3. **CSRF Requirement for State-Changing Requests**:
   - Every authenticated `POST`, `PUT`, `PATCH`, and `DELETE` request **must** send header `X-CSRF-Token: <csrfToken>`.
   - Read `hostelos_csrf` from `document.cookie` (or hold it in memory / read cookie dynamically after reload) and include it automatically in a shared JS API helper.
4. **Error Envelope**:
   - All failures return structured JSON:
     ```json
     {
       "ok": false,
       "code": "FORBIDDEN",
       "error": "Forbidden: requires Warden role."
     }
     ```
   - Status codes:
     - `400` — validation/malformed JSON/lifecycle error
     - `401` — unauthenticated or expired session (redirect to login screen)
     - `403` — insufficient role, cross-student access blocked, Pending/Rejected/inactive account, or CSRF/origin rejection
     - `404` — missing resource or unknown route
     - `405` — unsupported HTTP method
     - `409` — duplicate record, overlap, or full-room bed conflict
     - `413` — request body > 64 KiB
     - `429` — account login rate-limit cooldown active
     - `500` — CSV storage/recovery failure

---

## 2. Recommended Vanilla JS `apiFetch` Wrapper

```javascript
function getCsrfToken() {
  const match = document.cookie
    .split("; ")
    .find((row) => row.startsWith("hostelos_csrf="));
  return match ? decodeURIComponent(match.split("=")[1]) : "";
}

export async function apiFetch(path, options = {}) {
  const method = (options.method || "GET").toUpperCase();
  const headers = { ...(options.headers || {}) };

  if (options.body !== undefined && !(options.body instanceof FormData)) {
    headers["Content-Type"] = "application/json";
  }
  if (!["GET", "HEAD", "OPTIONS"].includes(method)) {
    const csrf = getCsrfToken();
    if (csrf) {
      headers["X-CSRF-Token"] = csrf;
    }
  }

  const response = await fetch(path, {
    ...options,
    method,
    headers,
    credentials: "include",
    body:
      options.body !== undefined && typeof options.body !== "string"
        ? JSON.stringify(options.body)
        : options.body,
  });

  const contentType = response.headers.get("Content-Type") || "";
  if (contentType.includes("text/csv")) {
    const csvText = await response.text();
    if (!response.ok) {
      throw new Error(`CSV download failed (${response.status})`);
    }
    return csvText;
  }

  const data = await response.json();
  if (!response.ok || data.ok === false) {
    const err = new Error(data.error || `HTTP ${response.status}`);
    err.status = response.status;
    err.code = data.code;
    throw err;
  }
  return data;
}
```

---

## 3. Startup & Role Routing Rules

1. On initial load, call `GET /api/health` (public, no auth required):
   - If `requiresCliSetup === true`: display a clear notice that first-time Warden bootstrap must be performed locally via CLI (`hostelos_api.exe --setup-warden` or `hostelos.exe`). Do **not** submit a Warden setup request from the browser.
2. Check active session via `GET /api/me`:
   - If `401`: route user to Login / Student Registration views.
   - If `200`: inspect `data.user.role` (`"Student"` vs `"Warden"`) and route to the respective dashboard. Never trust or store role in `localStorage` as authorization truth; always refresh from `/api/me`.
3. Do not store passwords or tokens in `localStorage` or `sessionStorage`. Only UI preferences (e.g., light/dark theme) belong in `localStorage`.

---

## 4. Module Endpoints & Payload Notes

### Authentication & Profile
- **Password handling**: Passwords are validated and verified literally without trimming leading or trailing spaces; the UI must never `.trim()` password inputs (whitespace-only passwords remain rejected per password policy).
- `POST /api/auth/register` — `{ name, rollNumber, password, preferredRoomId? }` -> `201` (`approvalStatus: "Pending"`).
- `POST /api/auth/login` — `{ identifier, password }` -> `200 { role, csrfToken, expiresAtUtc, user, student? }` (`user` contains `PublicUserView`, never `passwordHash`).
- `POST /api/auth/logout` *(Auth + CSRF)* -> `200`, clears cookies.
- `GET /api/me` *(Auth)* -> `{ user, hasStudent, student? }`.
- `PATCH /api/me` *(Auth + CSRF)* — `{ name }`.
- `POST /api/me/password` *(Auth + CSRF)* — `{ currentPassword, newPassword }`.
- **Warden Admin**:
  - `GET /api/students?status=pending|all`
  - `PATCH /api/students/:studentId/approval` *(CSRF)* — `{ approve: boolean, allocateRoomId?: string }`
  - `GET /api/users` — returns `PublicUserView[]` (no password hashes)
  - `PATCH /api/users/:userId/active` *(CSRF)* — `{ active: boolean }`
  - `POST /api/wardens` *(CSRF)* — `{ name, password }`

### Complaints
- `POST /api/complaints` *(Student + CSRF)* — `{ category, issue, description }`. Sending `safetyHazard` or `priority` is rejected with `400` so students cannot influence urgency. Backend rules automatically assign `P1`–`P4` and set `safetyHazard: true` for predefined emergencies (`Short circuit`, `Exposed live wire`, `Severe flooding`).
  - Supported `Furniture` issues: `Broken bed`, `Unsafe or unstable bed`, `Collapsed bed`, `Broken room door`, `Faulty door lock` (`P2`), `Damaged mattress`, `Broken study table`, `Broken chair`, `Damaged door handle`, `Broken cupboard or wardrobe`, `Damaged cupboard lock`, `Termite infestation in furniture` (`P3`), `Broken drawer`, `Jammed drawer`, `Loose drawer handle`, `Damaged shelves`, `Broken cupboard hinges` (`P4`).
  - Supported `Cleaning` issues: `Dirty bathroom`, `Unpleasant odour`, `Pest or insect infestation` (`P3`), `Routine room cleaning`, `Unclean common area`, `Overflowing dustbin`, `Garbage not collected` (`P4`). (`Hazardous waste` has been removed and returns HTTP `400` on new submissions while keeping historical CSV records readable.)
  - Unrecognized/custom issues (such as `Other furniture issue` / `Other cleaning issue`) receive provisional `P3` and `needsWardenReview: true`; Wardens can promote genuine emergencies to `P1` via `PATCH /api/complaints/:id/priority`.
  - If `safetyHazard` or `P1` (automatic or Warden-confirmed), `complaint.safetyInstructions` contains role-specific guidance (`Student` vs `Warden` view).
- `GET /api/complaints?category=&priority=&status=&deadlineState=` *(Student: own; Warden: all filtered)*.
- `GET /api/complaints/prioritized` *(Warden)* -> `{ pending, inProgress }`.
- `GET /api/complaints/:id` & `GET /api/complaints/:id/history` *(Student: own; Warden: any)*.
- `PATCH /api/complaints/:id/status` *(Warden + CSRF)* — `{ status: "In Progress"|"Resolved", resolutionNotes? }`.
- `PATCH /api/complaints/:id/priority` *(Warden + CSRF)* — `{ priority: "P1"|"P2"|"P3"|"P4", reason }`.
- `POST /api/complaints/undo` *(Warden + CSRF)* — `{ reason }`.

### Rooms & Transfers
- `GET /api/rooms?onlyAvailable=&block=&roomNumber=&minCapacity=` *(Student sees `RoomAvailabilityView` with no `occupantIds`; Warden sees `occupantIds`)*.
- `GET /api/rooms/my` *(Student)* -> `{ hasRoom, roomDisplay, roomId, blockNodeId, allocations, transfers }`. (`blockNodeId` is empty if unallocated or the hostel block is not linked to a campus location.)
- `GET /api/blocks`, `POST /api/blocks`, `PATCH /api/blocks/:id/node`, `PATCH /api/blocks/:id/active` *(Warden)*.
- `POST /api/rooms` — `{ blockId, roomNumber, capacity }` *(Warden + CSRF)*. `capacity` must be an integer in `1..6` (`1` Single Occupancy through `6` Six Sharing); `0`, negative, fractional, or `> 6` values return `400`.
- `PATCH /api/rooms/:id` *(Warden + CSRF)* — requires **exactly one** editable field per request (`{ capacity }` in `1..6` and `>= occupiedCount`, OR `{ roomNumber }` OR `{ active }`) to prevent partial multi-field updates (`400` if 0 or >1 fields are sent).
- `POST /api/allocations` (`{ studentId, roomId }`), `DELETE /api/allocations/:studentId`, `GET /api/allocations/history` *(Warden)*.
- `GET /api/transfers?status=pending|all` *(Student: own; Warden: pending or all)*, `POST /api/transfers` *(Student + CSRF: `{ toRoomId, reason }`)*, `PATCH /api/transfers/:id/decision` *(Warden + CSRF: `{ approve, note? }`)*.

### Mess Management
- `GET /api/mess/menu?weekday=` *(Auth)* -> `{ timezone: "Asia/Kolkata", timezoneOffsetMinutes: 330, menu, deadlines }`.
- `PUT /api/mess/menu` *(Warden + CSRF)* — `{ weekday, meal, menuText, enabled }`.
- `PUT /api/mess/deadlines` *(Warden + CSRF)* — `{ meal, cutoffTime, dayOffset, serviceTime }` (`dayOffset` must be `-1` previous day or `0` same day; cutoff must strictly precede service time).
- `GET /api/mess/preferences` *(Student)* -> own `MealPreference[]`.
- `PUT /api/mess/preferences` *(Student + CSRF)* — `{ mealDate: "YYYY-MM-DD", meal, attending: boolean }`.
  - Also available: `POST /api/mess/preferences/opt-out` and `DELETE /api/mess/preferences/opt-out`.
- `GET /api/mess/demand?date=YYYY-MM-DD&meal=Breakfast|Lunch|Dinner` *(Warden)* -> displays `summary.demandBasis` so UI never labels planned counts as actual food consumption. Note: hostel block filtering is not supported on this endpoint.
- `GET /api/mess/counts?fromDate=&toDate=&meal=&format=json|csv` *(Warden)*.

### Leave Management
- `GET /api/leaves?scope=pending|active|all&status=&fromAt=&toAt=` *(Student: own; Warden: role-filtered)*.
- `GET /api/leaves/:id` *(Student: own)*.
- `POST /api/leaves` *(Student + CSRF)* — `{ departureAt, returnAt, reason }` (`departureAt` / `returnAt` accept epoch seconds or ISO-8601 UTC `YYYY-MM-DDTHH:MM:SSZ`).
- `PATCH /api/leaves/:id` *(Student + CSRF)* — `{ departureAt, returnAt, reason }` (Pending only).
- `DELETE /api/leaves/:id` *(Student + CSRF)* — cancels Pending leave.
- `PATCH /api/leaves/:id/decision` *(Warden + CSRF)* — `{ approve: boolean, note }`.

### Campus Route Optimization (Read: Student & Warden; Write & Complaint Route: Warden Only)
- `GET /api/campus` *(Authenticated Student or Warden)* -> `{ nodes, edges }` (read-only campus locations and pathways; no private student or complaint data).
- `POST /api/campus/nodes`, `PATCH /api/campus/nodes/:id`, `DELETE /api/campus/nodes/:id` *(Warden + CSRF)*.
- `POST /api/campus/edges`, `PATCH /api/campus/edges`, `DELETE /api/campus/edges` *(Warden + CSRF)*.
- `GET /api/routes?from=<nodeId>&to=<nodeId>` *(Authenticated Student or Warden)* -> `{ route: { reachable, totalDistanceMetres, path } }`.
- `GET /api/routes/complaint/:complaintId?from=<nodeId>` *(Warden only)*.

### Analytics & CSV Exports (Warden Only)
- `GET /api/reports/overview`
- `GET /api/reports/complaints?fromAt=&toAt=&category=&priority=&block=` *(returns aggregated counts — no daily complaint trend time-series)*
- `GET /api/reports/rooms` *(overall counts; block-wise breakdown is computed client-side from Warden-only `GET /api/blocks` + `GET /api/rooms`)*
- `GET /api/reports/mess?fromDate=YYYY-MM-DD&toDate=YYYY-MM-DD` — both `fromDate` and `toDate` are required, and the inclusive range cannot exceed `366` days (`400` if missing, inverted, or >366 days).
- `GET /api/reports/leaves?fromAt=&toAt=` *(returns aggregated counts — no daily leave application trend time-series)*
- `GET /api/reports/export/:type` (`type` in `overview|complaints|rooms|mess|leaves`) -> `200 text/csv` download attachment (`type=mess` requires valid `fromDate` and `toDate` covering at most `366` inclusive days). Always render `*Display` / `"N/A"` whenever `*Percent === null` or `has* === false`. Machine-readable CSV headers/values follow the backend export contracts.

### Standardized Presentation Date & Time Format (Frontend & Console)
Internal API payloads and CSV storage retain canonical ISO-8601 (`YYYY-MM-DD`) and Unix epoch seconds. All user-facing presentation (including future Phase 3D Analytics & Reports) must use centralized `frontend/src/utils/format.ts` (and `backend/utils/DisplayFormat.h` for console output) in `Asia/Kolkata` (IST):
- **Date**: `DD-MM-YYYY` (e.g. `19-12-2026`)
- **Time**: `hh:mm AM/PM` (e.g. `06:00 PM`, two-digit hour, uppercase AM/PM)
- **Date & Time**: `DD-MM-YYYY, hh:mm AM/PM` (e.g. `19-12-2026, 06:00 PM`)
- **Date Range**: `DD-MM-YYYY to DD-MM-YYYY`
- **Date Inputs**: Always use the shared `DateInput` component (`frontend/src/components/ui/DateInput.tsx`) so visible inputs display `DD-MM-YYYY` regardless of browser locale while emitting canonical `YYYY-MM-DD`.
