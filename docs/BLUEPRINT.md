# Smart Campus Parking System - Technical Blueprint

## Project Vision

Build a professional, dynamic Smart Campus Parking Web Application with
C as the core backend language.

Core lifecycle:
`Search availability -> allocate/select slot -> 5-minute payment hold -> payment -> reservation -> entry -> occupied -> exit -> billing -> available`

## Architecture

`Browser (HTML/CSS/minimal JS) <-> HTTP/JSON API <-> C Web Backend <-> Parking/Booking/Security Engines <-> SQLite`

C owns slot allocation, booking/reservation logic, payment-hold state,
entry/exit, billing, emergency parking, queueing, concurrency, rate
limiting, validation, persistence, reporting, audit logging, and sensor
simulation.

## Technology Direction

-   C (C11/C17 after toolchain check)
-   GCC with warnings enabled
-   HTML5 + CSS3 + minimal vanilla JavaScript
-   HTTP + JSON
-   SQLite
-   Threads/mutexes where required
-   Git/GitHub
-   Reproducible Makefile build

## Users and Roles

-   Student/Faculty/Visitor: availability, vehicle, booking, simulated
    payment
-   Operator: physical entry/exit, reservation verification, vehicle
    lookup
-   Admin: system state, reports, audit logs, parking configuration,
    health
-   Emergency Authorized: dedicated emergency parking

Use role-based authorization.

## Parking State Machine

States: - AVAILABLE - PAYMENT_HOLD - RESERVED - OCCUPIED -
EMERGENCY_RESERVED - OUT_OF_SERVICE

Primary flow:
`AVAILABLE -> PAYMENT_HOLD -> RESERVED -> OCCUPIED -> AVAILABLE`

Failure/timeout: `PAYMENT_HOLD -> AVAILABLE`

Illegal transitions must be rejected by the C backend.

## Smart Allocation

Consider vehicle type, zone, distance, current state, reservations,
emergency restrictions, and user category. Start with an understandable
O(n) nearest-compatible-slot search.

## Five-Minute Payment Hold

When booking starts: 1. Lock shared state. 2. Re-check AVAILABLE. 3.
Atomically set PAYMENT_HOLD. 4. Store expiry = current time + 300
seconds. 5. Persist. 6. Unlock. 7. Return hold/countdown data.

Payment success before valid expiry -\> RESERVED. Decline/expiry -\>
AVAILABLE. Late/duplicate callbacks must be safely rejected or
reconciled.

The browser countdown is display-only; the C backend is authoritative.

Use a mock payment provider for the hackathon.

## Concurrency and Mutual Exclusion

Protect allocation, hold creation/expiry, payment confirmation,
reservation, entry/exit, queue mutation, emergency allocation, and
shared counters.

Prevent double booking, duplicate tickets, lost updates, corrupted
queues, and inconsistent states.

Required stress test: 100 simulated users compete for one final
compatible slot. Exactly one wins.

## Dynamic Web Interface

The browser must display real backend state. Booking, entry, exit,
expiry, reservation, and emergency actions update the parking map and
counters.

Start with short polling if it is the simplest reliable solution.
Upgrade to SSE/WebSockets only if justified.

Never fake dynamic state in the frontend.

## UI Views

### User Dashboard

Availability, zones/map, booking, hold countdown, confirmation,
feedback.

### Operator Dashboard

Entry, exit, reservation lookup, plate search, tickets, queue.

### Admin Dashboard

Total/available/occupied/reserved/held slots, emergency capacity,
occupancy, queue, revenue, peak hours, average stay, audit events,
health.

Use labels/icons as well as colors.

## Emergency Parking

Normal allocation never uses emergency-reserved spaces. Emergency
requests require authorization and use dedicated compatible capacity.
Handle full emergency capacity explicitly and safely.

## Waiting Queue

Use an appropriate C queue (e.g. linked list). Prevent duplicates,
respect compatibility and ordering, handle malloc/free correctly, and
protect concurrent mutation.

## Billing

Keep billing separate from allocation. Store entry/exit time, duration,
rate, category rule/discount, and final fee. Centralize configurable
rates.

## Persistence

Persist slots, reservations, active vehicles/tickets, active holds,
booking history, queue where appropriate, audit records, and roles.

Recommended initial store: SQLite. On startup, load/validate state,
reconcile expired holds, and preserve valid reservations/occupied slots.

## Security

-   authentication for protected functionality
-   role-based authorization
-   server-side validation of every external input
-   bounded strings and buffers
-   array/pointer checks
-   malloc/fopen/database return checks
-   safe memory cleanup
-   protection against relevant brute force, malformed requests,
    parameter tampering, unauthorized API access, path traversal,
    injection-style input, session misuse, flooding, and race abuse

Do not claim security features that are not implemented.

## Rate Limiting

Apply configurable limits to login, booking, payment initiation,
entry/exit, admin operations, reports, and sensor ingestion as
appropriate. Use user/session/IP identity based on endpoint. Return HTTP
429 when exceeded.

Test limit-1, exact limit, limit+1, bursts, cooldown, multiple clients,
and invalid-request spam.

## Robustness

Normal bad input or expected failure must not crash the C server or
corrupt state. Handle empty/oversized input, full parking, duplicate
plates, unknown exits, failed/expired payments, repeated requests,
malformed HTTP, persistence errors, allocation failures, restart during
holds, simultaneous operations, and full emergency capacity.

Fix priority: 1. crashes/data corruption 2. security/concurrency
failures 3. incorrect results 4. persistence failures 5. UX 6. cosmetics

## Testing

Every important function/API gets happy-path, boundary, negative,
integration, and relevant concurrency tests.

Mandatory cases include zero/one/max slots, empty/full lot, first/last
slot, duplicate/empty/overlong plate, unknown exit, final-slot
competition, payment success/decline/timeout, 4:59/expiry boundary,
duplicate/late callback, browser close/refresh, server restart, wrong
role, rate-limit boundary, emergency capacity, and persistence recovery.

## Audit Logging

Log hold creation/expiry, payment result, booking changes, entry/exit,
login failures, rate-limit triggers, emergency access, and admin
changes. Never log passwords, tokens, or payment credentials.

## IoT Simulation

Simulate IR/ultrasonic parking events through the same validated backend
logic used by normal operations. Architecture should allow later
replacement by real hardware.

## Reports

Derive occupancy, availability, revenue, peak hour, average stay,
bookings, expired holds/cancellations, emergency capacity, and queue
length from actual stored data.

## System Health

Where feasible expose real server, storage, sensor-simulator,
active-hold, and queue status. Never fake health data.

## Error Model

Use explicit errors such as INVALID_PLATE, SLOT_UNAVAILABLE,
PARKING_FULL, HOLD_EXPIRED, DUPLICATE_VEHICLE, VEHICLE_NOT_FOUND,
UNAUTHORIZED, RATE_LIMITED, EMERGENCY_CAPACITY_FULL, and STORAGE_ERROR.

## Suggested Structure

``` text
smart-campus-parking/
├── include/
│   ├── parking.h
│   ├── booking.h
│   ├── billing.h
│   ├── database.h
│   ├── auth.h
│   ├── queue.h
│   ├── rate_limit.h
│   ├── sensors.h
│   ├── reports.h
│   ├── logger.h
│   └── server.h
├── src/
│   ├── main.c
│   ├── server.c
│   ├── parking.c
│   ├── booking.c
│   ├── billing.c
│   ├── database.c
│   ├── auth.c
│   ├── queue.c
│   ├── rate_limit.c
│   ├── sensors.c
│   ├── reports.c
│   └── logger.c
├── web/
│   ├── index.html
│   ├── booking.html
│   ├── operator.html
│   ├── admin.html
│   ├── css/style.css
│   └── js/app.js
├── database/
├── tests/
├── docs/
├── Makefile
└── README.md
```

## API Direction

Conceptual endpoints: - GET /api/slots - GET /api/availability - POST
/api/bookings - POST /api/bookings/{id}/cancel - POST
/api/payments/simulate - POST /api/entry - POST /api/exit - GET
/api/queue - GET /api/reports - GET /api/admin/status

Finalize contracts before implementation. Frontend code never directly
modifies authoritative slot state.

## Development Roadmap

0.  Architecture/toolchain
1.  Core C parking engine
2.  Persistence
3.  C web/API layer
4.  Dynamic UI
5.  Booking + five-minute hold + mock payment
6.  Concurrency/mutex protection
7.  Authentication, RBAC, validation, rate limiting
8.  Emergency parking, queue, sensors, reports
9.  Boundary/concurrency/stress/restart testing
10. UI polish, documentation, demo rehearsal

Do not advance while core earlier phases are unstable.

## Priority

### MUST HAVE

C backend, real web UI, parking map, entry/exit, nearest allocation,
user categories, billing, persistence, dynamic availability, five-minute
payment hold, concurrency protection, validation, professional UI.

### STRONG VERSION

Authentication/RBAC, rate limiting, emergency parking, queue, audit
logging, reports, restart recovery, extensive tests.

### WOW/OPTIONAL

IoT simulation, concurrency stress demo, system-health dashboard, richer
analytics.

Cut WOW features before reliability.

## Demo Target

1.  Live dashboard/map.
2.  Student requests parking.
3.  Slot enters PAYMENT_HOLD.
4.  Competing request cannot take it.
5.  Mock payment succeeds -\> RESERVED.
6.  Entry -\> OCCUPIED and dynamic UI update.
7.  Emergency allocation.
8.  Exit -\> fee -\> AVAILABLE.
9.  Admin analytics/audit.
10. Controlled robustness/concurrency demonstration.
11. Architecture/future-sensor explanation.

## Engineering Principle

**Correctness -\> Data Integrity -\> Reliability -\> Security -\>
Understandability -\> User Experience -\> Advanced Features**

The project should impress because it is well engineered, not because it
contains unnecessary technologies.
