# HostelOS — Product Requirements Document

**Version:** 2.0 | **Date:** 15 December 2026  
**Owner:** Harshit | **Project type:** Independent academic/personal full-stack project  
**Status:** Requirements baseline; implementation in progress  
**Tagline:** Smarter hostel management through data structures and analytics.

## 1. Product vision

Build a genuinely functional hostel management application that centralises complaints, room allocation, mess planning, leave requests and operational reporting. HostelOS is a new, independently developed project inspired by the earlier group PBL, not a fork or a reuse of its source code. Keep the original group repository unchanged.

The application should demonstrate practical C++ programming, OOP, DSA, CSV file handling and frontend/backend integration at a level the owner can understand, maintain and explain in a viva or interview. Prioritise working features over feature count.

## 2. Problem statement and objectives

Manual complaint registers make urgent problems difficult to prioritise, room availability difficult to verify and historical records difficult to analyse. Disconnected systems also make meal planning and leave approvals inefficient.

Objectives:
- Prioritise maintenance according to actual severity and track deadlines.
- Maintain accurate room capacity and student allocations, including transfers.
- Estimate meal demand before preparation using student preferences.
- Digitise leave requests and warden decisions.
- Calculate shortest paths on a configurable hostel campus graph.
- Provide meaningful reports calculated from persisted records.
- Provide secure, role-based access and a responsive interface connected to a single C++ backend.

## 3. Scope and boundaries

| Module | Required scope |
|---|---|
| 1. Complaint management | Registration, rule-based priority, escalation, status, history, search |
| 2. Room management | Dynamic capacity, allocation, availability, transfer requests |
| 3. Mess management | Configurable meals, weekly menu, opt-out preferences, deadlines, counts |
| 4. Leave management | Dated applications, edits/cancellation before decision, approval/rejection |
| 5. Route optimisation | Configurable campus graph and Dijkstra shortest paths |
| 6. User management | Student registration with approval, login, profile, permissions |
| 7. Analytics and reporting | Actual complaint, room, meal and leave metrics; CSV exports |

Out of scope: staff accounts/dashboard, automated staff allocation, student satisfaction ratings, complaint reopening, fee/payment management, visitor/gate passes, attendance, laundry, lost and found, notices, separate notification centre, AI chatbot, biometric/GPS tracking, SQL databases, cloud infrastructure and integration with a live college ERP. A recurring problem is submitted as a new complaint. Maintenance coordination remains offline. This is a local/small-hostel prototype, not a certified production deployment.

## 4. Current development baseline

Day 1: private GitHub repository HostelOS, local project outside OneDrive, initial README, PRD and Git configuration. Day 2: initial console menu and headers User.h, Student.h, Warden.h, MaintenanceStaff.h and Complaint.h; basic inheritance, getters, category/priority/status validation. Day 2 local commit exists; last reported push failed because GitHub was unreachable. Final post-edit build and current remote state must be verified.

Required changes before new features: remove maintenance staff login and role from active workflows; remove Assigned status and mandatory staff allocation; retain User/Student/Warden inheritance; extend Complaint with specific issue and timestamps; replace category-only priority mapping. Inspect references before removing unused class files. Fix input parsing so inputs such as `1abc` are rejected. Validate required fields, not just category. No complaint manager, persistent storage, web API or functional frontend should be assumed complete.

## 5. Roles and permissions

| Action | Student | Warden |
|---|---|---|
| Register account | Request own account | Approve/reject requests |
| View/update profile | Own permitted fields | Manage student records |
| Complaints | Submit and view own | View all, prioritise, update status, undo eligible change |
| Rooms | View availability, request preferred room/transfer | Create/edit rooms, allocate, approve/reject transfers |
| Mess | View menu and change own preferences before cutoff | Configure menu, meals, deadlines and view counts |
| Leave | Submit, edit/cancel pending own requests | Review and decide requests |
| Routes | Not required | Configure graph and calculate maintenance route |
| Reports/settings | Own records only | Hostel-wide reports and configuration |

Enforce permissions on the server, not just by hiding UI controls. Students cannot access other students' private records or change their own role or approval status. No maintenance worker account is needed; the warden informs the plumber/electrician/etc. outside the system.

## 6. Functional requirements

### 6.1 Complaint management (CMP)

- CMP-01: An approved student submits a complaint with category, specific issue and description. Derive student identity and current room from authenticated records; store a room snapshot so transfers do not change historical complaints. Generate a unique persistent ID (e.g. CMP-1001).
- CMP-02: Use a configurable or centrally defined rule table to assign priority and emergency safety-hazard status strictly by category and specific issue, not student-selected urgency flags. Recognised immediate emergencies (such as short circuits, exposed live wires, and severe flooding) automatically receive `P1` and safety-hazard protection; unknown/other issues receive provisional `P3` and are flagged for warden review so a warden can upgrade genuine emergencies to `P1`. Do not claim AI-based classification.

| Category | Specific problem example | Priority |
|---|---|---|
| Electrical | Short circuit / Exposed live wire | P1 |
| Electrical | Complete room power failure | P2 |
| Electrical | Faulty tubelight | P3 |
| Plumbing | Severe flooding | P1 |
| Plumbing | Water supply unavailable / Overflowing toilet | P2 |
| Plumbing | Leaking tap | P3 |
| Furniture | Broken bed / Unsafe or unstable bed / Collapsed bed / Broken room door / Faulty door lock | P2 (P1 if immediate hazard) |
| Furniture | Damaged mattress / Broken study table / Broken chair / Damaged door handle / Broken cupboard or wardrobe / Damaged cupboard lock / Termite infestation in furniture | P3 |
| Furniture | Broken drawer / Jammed drawer / Loose drawer handle / Damaged shelves / Broken cupboard hinges | P4 |
| Cleaning | Dirty bathroom / Unpleasant odour / Pest or insect infestation | P3 |
| Cleaning | Routine room cleaning / Unclean common area / Overflowing dustbin / Garbage not collected | P4 |

- CMP-03: Default service targets are measured from submission, including waiting time.

| Priority | Target | Warning at 75% |
|---|---:|---:|
| P1 Critical | 1 hour | 45 minutes |
| P2 High | 4 hours | 3 hours |
| P3 Medium | 24 hours | 18 hours |
| P4 Low | 24 hours | 18 hours |

P1 requires immediate attention; the one-hour target is not permission to wait. These are service goals, not guaranteed repair times. Warden may configure shorter targets (positive, at most 24 hours, preserving priority order). Snapshot the target for each complaint. On manual priority change, recalculate the deadline from original submission, never reset waiting time; record the reason and old/new values. Changes to default settings apply to new complaints unless explicitly migrated.

- CMP-04: Lifecycle: Pending → In Progress → Resolved. Warden marks In Progress when maintenance is coordinated offline; warden confirms completion and records resolution notes. No Assigned, Closed, Reopened or satisfaction states. Students only submit/view. Resolved records are retained.
- CMP-05: At 75% of target show approaching deadline; at 100% flag escalation and overdue duration. Escalation is a derived flag independent of status, not an extra status. Recompute from timestamps on startup, reads and periodic dashboard refresh; no external messaging required. Resolved records stop escalating, but preserve whether the deadline was missed.
- CMP-06: Implement binary heap for P1–P3 pending work and FIFO for P4. P1 precedes P2, then P3, then P4; within a priority use oldest submission first and ID as deterministic tie-breaker. Escalated items get visible attention without outranking a genuine higher-priority emergency; same-priority FIFO remains intact. In-progress items appear separately, including overdue warnings. Rebuild/reindex on priority changes; do not duplicate entries or lose records when viewing queues.
- CMP-07: Hash-based ID lookup, filters by priority/status/category/date/block/room, search by ID. Warden can review full history. Store creation, work-start, update, resolution and deadline timestamps.
- CMP-08: Stack-based undo for the latest eligible warden status change. Record actor, before/after values and timestamp; validate no conflicting later change before undo. Undo is an audited correction, not a student reopening feature. Restore queue/index and timestamp consistency; append a compensating history event. Do not erase history. Persist sufficient history to reconstruct eligible undo state after restart.
- CMP-09: If a safety issue is reported, show role-specific immediate safety instructions configured by the hostel (instructing students to stay away and contact the warden/campus emergency services, and instructing wardens to arrange urgent maintenance/emergency response and secure the area); the app is not an emergency response service.

### 6.2 Room management (ROOM)

- ROOM-01: Warden creates blocks and rooms with unique room ID, block, room number and integer capacity strictly between 1 and 6 beds (1 Single Occupancy through 6 Six Sharing). Room numbers may repeat across blocks, but block + room number must be unique. Reject zero, negative, fractional, or >6 capacities on creation and capacity edits while preserving any previously persisted historical records cleanly. Use dynamic vectors for occupants.
- ROOM-02: Available beds = capacity − active allocations. Students see capacity and availability, not other residents' private details. Warden sees occupants. Search/filter by block, room number, capacity and availability.
- ROOM-03: Students may request a preferred available room during registration; warden approves account and allocation after checking capacity. A student may have at most one active allocation. Approved students without a room may view availability but cannot submit room-specific complaints until allocated.
- ROOM-04: Student requests transfer with target room and reason. Pending/Approved/Rejected states; warden checks active allocation and destination capacity again at approval. Prevent same-room transfers and duplicate pending requests. Transfer must release old allocation and create new allocation as one logical operation; failure leaves original allocation intact. Record dates and decision reason.
- ROOM-05: Warden may allocate/remove/transfer students and change capacity, but cannot reduce capacity below occupancy or delete occupied rooms. Prefer deactivation for historical references. Update analytics immediately after committed changes.

### 6.3 Mess management (MESS)

- MESS-01: Warden configures enabled meals (breakfast, lunch, dinner) and weekly menu by weekday and meal. Students view the menu and date-specific meal selections.
- MESS-02: Opt-out default: approved, actively allocated residents are counted as attending enabled meals unless they opt out before cutoff. Proposed rule: approved leave excludes meals on full absence days; partial-day leave handling should be confirmed before coding. Do not count unapproved accounts.
- MESS-03: Configurable meal cutoffs. Proposed initial defaults: breakfast 22:00 previous day; lunch 09:00 same day; dinner 16:00 same day. Use hostel local timezone (Asia/Kolkata proposed). Server time is authoritative. Validate cutoffs occur before meal service; allow changes only before cutoff. Reject late writes even if UI is stale.
- MESS-04: Warden sees live estimated meal counts before cutoff and a persisted final count at cutoff. On restart, finalise missed cutoffs using recorded eligible residents/preferences as of cutoff. Preserve finalised counts; later edits to settings must not silently rewrite history. Label counts as planned demand, not actual attendance or measured food waste.
- MESS-05: Provide daily/weekly counts and CSV export. No payment or food ordering integration.

### 6.4 Leave management (LEAVE)

- LEAVE-01: Student submits departure and return date/time and reason. Validate return after departure, no past departure for new requests, and no overlapping active approved/pending requests.
- LEAVE-02: Pending requests can be edited or cancelled by the owner; warden approves or rejects with optional note (reason required for rejection proposed). States: Pending, Approved, Rejected, Cancelled. Preserve decision timestamps and history.
- LEAVE-03: Review pending requests in FIFO submission order. Editing does not reset original submission time. Warden may inspect any request; no automatic approval. Approved requests cannot be silently edited by students. Any later correction is a separately audited warden action (proposed).
- LEAVE-04: Show own history to students and hostel-wide date/status filters to warden. No gate pass, attendance or physical presence claims.

### 6.5 Route optimisation (ROUTE)

- ROUTE-01: Warden configures campus locations (maintenance office, hostel blocks, junctions) and weighted connections. Use unique node IDs and positive distances in metres; default graph undirected. Link blocks to nodes. Provide a small fictional sample campus, not an assumed real map.
- ROUTE-02: Implement Dijkstra in C++ using adjacency lists and a min-priority queue. Return shortest distance and ordered node path from maintenance office (or chosen source) to complaint block. Handle unreachable destinations, invalid nodes and source=destination.
- ROUTE-03: Wardens and authenticated approved Students may view shortest routes as text and a simple schematic diagram; graph configuration and complaint-specific maintenance routing remain strictly Warden-only. No staff tracking, GPS, or claims of real-time navigation. Persist graph changes and validate edges before saving.

### 6.6 User management and authentication (USER)

- USER-01: Student self-registration with unique student/roll ID, name, password and optional preferred room. Warden approves/rejects; pending accounts cannot access operational modules. Provide safe initial warden setup without hardcoded credentials.
- USER-02: Login/logout with server-side sessions and role checks. Use a maintained password hashing library (Argon2id or bcrypt, depending on Windows build compatibility); unique salts, no plaintext passwords or custom hashing. Never expose hashes via API. Session expiry, random tokens, HttpOnly/SameSite cookies, CSRF protection for state-changing cookie-authenticated requests, and basic login throttling.
- USER-03: Profile view and permitted edits; password change requires current password. Warden can deactivate accounts, with allocation consistency checks. Preserve historical records. Do not expose real personal data in sample files or logs.
- USER-04: User base class with encapsulated identity/role; Student and Warden derived classes. No active MaintenanceStaff role. Validate role and approval status on every protected endpoint.

### 6.7 Analytics and reporting (REPORT)

Warden-only dashboard, calculated from persisted data. Date/block/category/priority filters where relevant. No fabricated counters.

| Metric | Definition |
|---|---|
| Complaint counts | Number by status, category, priority and block |
| Resolution rate | Resolved / submitted complaints in selected submission cohort × 100 |
| Mean resolution time | Mean of resolvedAt − createdAt for resolved complaints in cohort |
| On-time resolution | Resolved by deadline / resolved complaints × 100 |
| Overdue backlog | Unresolved complaints at or beyond deadline |
| Occupancy | Active allocated beds / total active room capacity × 100 |
| Available beds | Total capacity − active allocations |
| Meal demand | Planned/finalised counts by meal and date |
| Leave statistics | Counts by status and selected application date range |

Show N/A when denominator is zero. Clearly label time windows, snapshot metrics versus historical cohorts, and units. Export filtered reports to CSV with headers, correct escaping and spreadsheet formula-injection protection. No individual staff performance or student satisfaction metrics. Charts use lightweight, theme-aware components driven strictly by API data (note: complaint and leave endpoints provide aggregated cohort summaries rather than daily trend time-series, and block-wise occupancy is composed from live blocks and rooms endpoints).

## 7. Architecture and technology

Browser (React, TypeScript, Vite, Tailwind CSS, React Router, Fetch API) ↔ Crow HTTP/JSON REST API ↔ C++ service/manager layer ↔ reusable CSV repository layer ↔ local data files. C++17 proposed for standard library support; Windows/g++ environment. Use CMake or a documented reproducible build command after checking dependency compatibility. Use Vite's `/api` dev proxy (`127.0.0.1:8080`) during development and same-origin serving where practical. Console harness remains useful for module tests; it must use the same managers as the API.

| Component | Choice |
|---|---|
| Backend | C++ with OOP and DSA |
| Persistence | CSV only; no SQL |
| Web server | Crow |
| Frontend | React, TypeScript, Vite, Tailwind CSS, React Router, Fetch API |
| API | JSON over HTTP |
| Version control | Private GitHub repo, GitHub Desktop |
| Development assistant | Antigravity, review changes before accepting |

### 7.1 Proposed repository layout

```text
HostelOS/
  backend/
    main.cpp
    models/          # User, Student, Warden, Complaint, Room, LeaveRequest...
    managers/        # complaint, room, mess, leave, route, user, report
    dsa/             # heap, queue, hash index, undo stack, graph
    storage/         # CSV parser, repositories, safe writes/recovery
    api/             # Crow routes, auth middleware, JSON validation
    tests/           # unit and integration tests
  frontend/
    index.html
    package.json
    vite.config.ts
    src/             # api/, components/, context/, layouts/, pages/, routes/, types/
  data/              # runtime CSVs, backups (ignored)
  samples/           # fictional demo CSVs/templates
  docs/PRD.md
  README.md
  .gitignore
  CMakeLists.txt     # proposed
```

Preserve existing files until imports/build are updated; avoid unnecessary mass refactoring. Names are proposed, not mandatory if a simpler structure works.

### 7.2 DSA responsibilities

| Structure | Application | Expected complexity |
|---|---|---|
| Binary heap | P1–P3 pending complaints | Insert/pop O(log n), peek O(1) |
| FIFO queue | P4 complaints, pending leave | Enqueue/dequeue O(1) |
| Hash table | Complaint/student ID lookup | Expected O(1), worst O(n) |
| Stack | Eligible status undo | Push/pop O(1) |
| Vector | Dynamic occupants and collections | Append amortised O(1) |
| Graph + Dijkstra | Campus routing | O((V+E) log V) with heap |
| Sorting/aggregation | Reports | O(n log n) sort, O(n) scan |

Implement educational core heap, FIFO, hash and stack logic clearly; standard containers may serve as underlying storage. Document collision handling, resizing and queue/index consistency. Dijkstra may use std::priority_queue. Do not duplicate business logic in JavaScript. Complexity refers to in-memory operations, not CSV persistence cost.

## 8. CSV data design and integrity

Proposed headers below are a starting contract. Keep identifiers immutable; use ISO 8601 timestamps with timezone/UTC convention and consistent date formatting. Use UTF-8, proper quoted CSV fields including commas, quotes and embedded newlines. Do not use naive comma splitting. Empty optional fields are empty strings, not fabricated values.

```text
users.csv: userId,name,role,passwordHash,approvalStatus,active,createdAt
students.csv: studentId,userId,rollNumber,preferredRoomId
hostel_blocks.csv: blockId,name,nodeId,active
rooms.csv: roomId,blockId,roomNumber,capacity,active
room_allocations.csv: allocationId,studentId,roomId,startAt,endAt
room_transfers.csv: transferId,studentId,fromRoomId,toRoomId,reason,status,createdAt,decidedAt,decidedBy,decisionNote
complaints.csv: complaintId,studentId,roomId,category,issue,description,priority,status,createdAt,deadlineAt,startedAt,resolvedAt,updatedAt,resolutionNotes
complaint_history.csv: eventId,complaintId,actorId,eventType,oldValue,newValue,reason,createdAt
leave_requests.csv: leaveId,studentId,departureAt,returnAt,reason,status,createdAt,updatedAt,decidedAt,decidedBy,decisionNote
mess_menu.csv: weekday,meal,menuText,enabled
meal_preferences.csv: studentId,mealDate,meal,attending,updatedAt
meal_deadlines.csv: meal,cutoffTime,dayOffset,serviceTime
meal_counts.csv: mealDate,meal,finalCount,cutoffAt,finalisedAt
campus_nodes.csv: nodeId,name,type
campus_edges.csv: fromNodeId,toNodeId,distanceMetres
settings.csv: key,value
activity_history.csv: eventId,actorId,entityType,entityId,action,createdAt,details
```

Additional history/version records may be needed for meal cutoff reconstruction and safe undo; design before implementation. Keep password hashes only in users.csv. Store no live session tokens in publicly accessible files.

Storage requirements:
- Central repositories own parsing, validation, loading and saving. Initialise missing files with headers; malformed existing files must not be silently overwritten. Validate unique IDs, foreign references, capacities, enums and timestamps. Generate IDs safely across restarts; never reuse deleted IDs.
- Load data at startup and rebuild in-memory indices. CSV is the persistent source of truth; update caches only after successful commits. Handle failed reads/writes with explicit errors.
- Serialise writes and protect shared state with mutexes; support one backend process per data directory. Use temporary files, flush/close and platform-appropriate safe replacement, plus backups. Never assume a rename alone makes a multi-file update atomic.
- For operations spanning files (registration/allocation, transfers, status/history), use a simple transaction journal or recoverable staged commit with rollback/replay on startup. Test interrupted writes and recovery. If recovery cannot be assured, fail safely and report the problem rather than accepting partial updates.
- Keep runtime data, backups, temp files, credentials and compiled executables out of Git. Commit only schema/templates and fictional sample data. Never serve data/ as static files.
- CSV is appropriate for this learning project but not a guarantee of large-scale concurrency or production durability. Keep storage interfaces separable for a later database migration.

## 9. Proposed API contract

Endpoint names are proposed; implement only after corresponding managers pass tests. All protected requests use authenticated identity, not a client-supplied role. JSON errors contain a stable code and readable message. Use 400 invalid input, 401 unauthenticated, 403 forbidden, 404 missing, 409 conflict, 500 storage/internal failure; return success only after persistence succeeds.

| Method / path | Purpose |
|---|---|
| POST /api/auth/register | Student registration |
| POST /api/auth/login; POST /api/auth/logout | Session lifecycle |
| GET /api/me; PATCH /api/me | Own profile |
| GET /api/students; PATCH /api/students/:id/approval | Warden student review |
| GET /api/complaints; POST /api/complaints | Role-filtered list/create |
| GET /api/complaints/:id | Authorised detail/history |
| PATCH /api/complaints/:id/status | Warden status update |
| PATCH /api/complaints/:id/priority | Warden override with reason |
| POST /api/complaints/undo | Eligible warden undo |
| GET /api/rooms; POST /api/rooms; PATCH /api/rooms/:id | Availability and warden room management |
| POST /api/allocations; DELETE /api/allocations/:id | Warden allocation/release |
| GET /api/transfers; POST /api/transfers; PATCH /api/transfers/:id/decision | Room transfer workflow |
| GET /api/mess/menu; PUT /api/mess/menu | View/configure menu |
| GET /api/mess/preferences; PUT /api/mess/preferences | Own dated meal preferences |
| GET /api/mess/counts; PUT /api/mess/deadlines | Warden demand/configuration |
| GET /api/leaves; POST /api/leaves; PATCH /api/leaves/:id | Role-checked leave workflow |
| GET /api/campus; PUT /api/campus | Read-only graph view (authenticated Student & Warden); configuration (Warden only) |
| GET /api/routes?from=...&to=... | Shortest path query (authenticated Student & Warden) |
| GET /api/reports/summary; GET /api/reports/export | Warden metrics/CSV download |
| GET /api/settings; PATCH /api/settings | Warden configuration |

Use pagination/filtering where helpful; reject unknown fields and invalid state transitions. Define exact request/response schemas in docs as endpoints are implemented.

## 10. Frontend requirements

Modern, minimal responsive dashboard, light/dark themes, consistent typography and spacing. Suggested neutral/navy/blue palette; red/amber urgency labels with text, not colour alone. Desktop sidebar and mobile-friendly navigation. No marketing landing page required.

Student pages: login/register/approval pending, dashboard, new complaint and own complaint history, room availability/transfer, mess menu/preferences/cutoff countdown, leave requests, profile.

Warden pages: overview with overdue/urgent complaints and occupancy, complaint queue/detail/history, student approvals, rooms and transfers, mess menu/deadlines/counts, leave review, campus routes, analytics/export and settings.

Every data-dependent screen must support loading, empty, error and success states. Disable duplicate submissions; confirm consequential actions; refresh from backend after writes. Show deadlines in hostel local time. Use accessible labels, keyboard focus and readable status badges. Store only harmless preferences (e.g. theme) in localStorage, not credentials or authoritative records. Never substitute frontend-only demo logic for backend functionality.

## 11. Non-functional requirements

- Correctness: no overbooking, duplicate active allocations, invalid state transitions or lost committed records.
- Security: role/ownership checks, secure password hashing, session expiry, input length limits, HTML escaping, CSRF protection and safe file paths. Local HTTP only for development; HTTPS and further security review required before real deployment.
- Reliability: explicit storage errors, backups and tested recovery; restart restores records and queue order.
- Maintainability: small classes/functions, meaningful names, standard C++ where possible, comments explaining DSA, no unnecessary frameworks.
- Performance: avoid repeated full-file reads per request; benchmark with fictional data rather than claiming unmeasured speed. Initial target is one small hostel/local demonstration.
- Privacy: minimal personal data, no sensitive information in Git, logs or public exports.
- Usability: responsive layouts, clear forms, accessible navigation and feedback.

## 12. Acceptance tests and definition of done

| ID | Test | Expected result |
|---|---|---|
| T01 | Build existing and revised backend | Documented command succeeds; warnings reviewed |
| T02 | Register pending student, approve, login/logout | Access blocked until approval; session invalidated on logout |
| T03 | Student requests another student's complaint | Denied; no private data returned |
| T04 | Short circuit vs faulty tubelight | P1/1h vs P3/24h |
| T05 | Mixed priorities and equal-priority timestamps | P1>P2>P3>P4, FIFO ties; no duplicate queue records |
| T06 | P3/P4 at 18h and 24h | Warning then escalation; resolved items stop escalating |
| T07 | Override priority after waiting | Deadline based on original submission; history recorded |
| T08 | Pending→In Progress→Resolved and invalid transition | Valid changes persist; invalid rejected |
| T09 | Undo latest eligible status change | State/index restored; compensating audit event |
| T10 | Create 1-, 2-, 3-, 6-bed rooms | Correct capacity and availability |
| T11 | Two requests compete for final bed | Only one allocation succeeds |
| T12 | Transfer to full room or interrupted write | Original allocation retained; no partial transfer |
| T13 | Reduce capacity below occupancy | Rejected |
| T14 | Meal opt-out before/at cutoff | Before accepted; at/after rejected |
| T15 | Restart after missed cutoff | Final count reconstructed and persisted |
| T16 | Invalid/overlapping leave; edit/cancel pending | Invalid rejected; valid pending changes saved |
| T17 | Dijkstra known graph/disconnected graph | Correct shortest path or explicit no-route result |
| T18 | CSV commas, quotes, newline, malformed records | Round-trip valid data; malformed data not overwritten |
| T19 | Restart and failed write/recovery | Records, IDs and indices consistent; no false success |
| T20 | Reports with known fixtures/empty data | Correct formulas; N/A for zero denominator |
| T21 | CSV export with formula-like input | Escaped, safe spreadsheet output |
| T22 | Browser action and backend restart | Actual persisted changes visible; no localStorage substitute |
| T23 | Invalid menu input such as 1abc and EOF | Rejected or clean exit |
| T24 | Mobile/desktop and keyboard navigation | Usable forms, focus and readable status |

Use isolated temporary test data and an injectable clock for deadline tests. Test each manager before API integration. Record actual commands/results, failures and limitations; never claim unrun tests passed. Done means all seven modules work end-to-end, data survives restart, permissions are enforced, acceptance tests pass or documented blockers are explicitly accepted, and README explains setup/build/run/demo.

## 13. Development roadmap

| Stage | Deliverable |
|---|---|
| Day 1–2 | Repository, initial PRD, OOP foundation (reported complete; remote push pending) |
| Day 3 | Update models, shared CSV layer, complaint manager, priority/queue/index/history, tests |
| Day 4 | Rooms, allocations/transfers, mess and leave managers; persistence tests |
| Day 5 | Graph/Dijkstra, authentication, role checks, backend integration |
| Day 6 | Analytics, CSV exports, Crow API and API tests |
| Day 7 | Student and warden frontend, responsive integration |
| Day 8 | End-to-end tests, recovery checks, README, demo data, final commits |

This is an ambitious sequence, not a guaranteed eight-day completion date. Authentication, CSV recovery and Crow setup may require extra time. Split stages when needed; do not sacrifice correctness to meet an estimate. Commit small tested changes; push when network access returns.

## 14. Antigravity implementation instructions

Read this PRD and inspect the current HostelOS repository first. Work only in the independent HostelOS project, not the previous group repository. Report current files, build status and conflicts with this PRD before major edits. Preserve working code where appropriate. Use Request Review and propose manageable changes in stages.

Start with Day 3: remove obsolete staff workflow, update complaint model and priority rules, implement reusable CSV storage and complaint manager, then test priority ordering, deadlines, persistence and invalid input. Do not attempt all seven modules in one agent run. Explain new classes and DSA in simple terms, provide exact build/test commands and list changed files. Ask before introducing dependencies or changing confirmed requirements. Do not commit secrets, real data or binaries. Do not claim tests passed unless actually executed.

## 15. Decision register and remaining implementation details

Confirmed: seven modules; two roles; offline maintenance coordination; three complaint statuses; no satisfaction/reopening; priority targets 1/4/24/24 hours; dynamic beds; transfer requests; meal deadlines; CSV storage; C++/Crow/React+TypeScript+Vite+Tailwind CSS frontend; no SQL. Other recommendations accepted in discussion: registration and room preference with warden approval, configurable meals, opt-out default, editable/cancellable pending leave, configurable campus, light/dark responsive UI.

Proposed defaults needing verification during implementation: exact CSV headers and API names, initial meal cutoff/service times, leave-to-meal eligibility rules, password hashing library and build system, unknown complaint fallback, sample graph, exact undo eligibility, report date conventions and recovery mechanism. These are implementation proposals, not evidence of completed code. Confirm any material change with the owner.

This document replaces the earlier HostelOS planning baseline once saved as docs/PRD.md. The exact original HostelOS PRD file was not available for direct comparison when drafting this version; requirements were consolidated from the current project discussion and the available Day 2 code context. The previous HostelSync PRD is not the baseline for this independent implementation.
