# Smart Campus Parking System - Development Rules for Antigravity

## Source of Truth

Before major work, read `docs/BLUEPRINT.md`,
`docs/PROJECT_REQUIREMENTS.docx` if present, and this file. If they
conflict, stop and explain the conflict. Do not silently weaken
requirements.

## C Must Remain the Core

Do not replace the authoritative backend/business logic with Node.js,
Python, PHP, Java, Go, or another application backend. HTML/CSS and
minimal browser JavaScript are allowed. Explain and get approval for
major non-C dependencies.

## Build Incrementally

Do not build everything at once. Before each phase: state objective,
files, risks, and success tests. After each phase: compile, test, report
failures, and fix critical failures before proceeding.

## Core Before WOW

Prioritize core parking correctness, persistence, web/API, dynamic UI,
booking/hold, concurrency, security, then advanced features and polish.

## Never Fake Backend Behavior

Do not hard-code fake availability, randomly change slots, implement
holds only in JavaScript, fake health metrics, or generate reports from
invented data. The C backend/database is authoritative.

## Backend-Enforced Five-Minute Hold

Atomically check availability, set PAYMENT_HOLD, store expiry, block
competing allocation, persist, and release on decline/expiry. Convert to
RESERVED only after valid payment success. Test payment/expiry races.

## Concurrency Is Mandatory

Protect shared mutable state. Never use unsafe check-then-update booking
logic. Test two users and many users competing for the same slot,
concurrent entry/exit, queue mutation, and payment-vs-expiry races.
Exactly one contested booking may win. Avoid deadlocks.

## Security Is Built In

Treat all external input as untrusted. Validate server-side, enforce
authorization, rate-limit sensitive endpoints, bound buffers, check
pointers/indices/allocations, and never log passwords/tokens/payment
secrets.

## Robust C Rules

Compile with strong warnings and investigate them. Check pointer
validity, array bounds, string lengths,
allocation/file/database/thread/mutex/HTTP results. Release resources
correctly. Avoid unnecessary global mutable state and keep functions
focused.

## State Machine Is Authoritative

Legal slot states are AVAILABLE, PAYMENT_HOLD, RESERVED, OCCUPIED,
EMERGENCY_RESERVED, and OUT_OF_SERVICE. All transitions go through
defined backend logic. Reject illegal transitions.

## Persistence and Integrity

Use transactions where appropriate. Do not report success before
required persistence succeeds. On startup validate state, reconcile
expired holds, preserve valid reservations/occupancy, and fail safely.
Never silently wipe state because loading failed.

## Emergency Parking

Normal users never receive emergency-reserved spaces. Emergency access
requires authorization. Do not repurpose emergency capacity when normal
parking is full.

## Rate Limiting

Limits are configurable and use appropriate user/session/IP identity.
Return HTTP 429 when exceeded. Test boundaries, bursts, cooldown, and
multiple clients.

## Testing Is Part of Every Feature

A feature is incomplete until important failure paths are tested.
Include happy path, invalid input, boundaries, repeated requests,
persistence/restart where relevant, and concurrency where relevant.

Mandatory final stress test: 100 simulated clients compete for one final
compatible slot; exactly one succeeds.

## Defect Priority

Fix in this order: 1. crashes/data corruption 2. security
vulnerabilities 3. concurrency/race failures 4. wrong business results
5. persistence failures 6. broken UX 7. cosmetic issues

## No Buzzword Scope Creep

Do not add AI, blockchain, facial recognition, ANPR, microservices,
Kubernetes, cloud complexity, or a mobile app without explicit approval.

## Keep It Explainable

For advanced concepts explain what they are, why needed, where used,
what fails without them, and how the team can explain them to judges.

## Git Discipline

Make small coherent changes. Do not mix unrelated refactors with feature
work. Keep the main build working. Do not commit binaries, secrets,
credentials, IDE clutter, or generated junk.

## Documentation Discipline

Update documentation when architecture, API, or state behavior changes.
Record important decisions and tradeoffs. Do not let implementation
silently drift from the blueprint.

## API Discipline

Frontend requests operations; it never authoritatively sets backend
state. Do not blindly accept client-supplied status, price, role, or
authorization. Use meaningful HTTP status codes and structured errors.

## Error Handling

Prefer explicit errors such as INVALID_PLATE, SLOT_UNAVAILABLE,
PARKING_FULL, HOLD_EXPIRED, DUPLICATE_VEHICLE, VEHICLE_NOT_FOUND,
UNAUTHORIZED, RATE_LIMITED, EMERGENCY_CAPACITY_FULL, and STORAGE_ERROR.
Return safe user messages and keep detailed diagnostics in protected
logs.

## UI Rules

UI must be dynamic, readable, responsive, professional, and
backend-driven. Do not rely on color alone. Avoid excessive animation.
UI polish never outranks reliability.

## Payment Rule

Use a mock payment provider unless real payment integration is
explicitly approved. Keep payment behind a replaceable interface. Never
collect/store real card credentials in custom code.

## Ask Before Major Architectural Changes

Request approval before changing core language, storage strategy, slot
state machine, web architecture, payment-hold semantics, concurrency
strategy, removing a locked requirement, or adding a large
framework/dependency.

## Definition of Done

A feature is done only when normal flow works, important
invalid/boundary cases pass, relevant concurrency is safe, persistence
is correct, UI reflects authoritative state, required events are logged,
build is clean, and the team can explain it.

## First Action in a New Antigravity Session

1.  Read `docs/BLUEPRINT.md`.
2.  Read this file.
3.  Inspect the repository.
4.  Identify the current phase.
5.  Summarize what already works.
6.  Identify the next smallest safe milestone.
7.  Propose files and tests for that milestone.
8.  Ask before any major architectural decision.

## Final Principle

**Correctness -\> Data Integrity -\> Reliability -\> Security -\>
Understandability -\> User Experience -\> Advanced Features**

Build a system the team can defend technically in front of judges, not
merely one that looks impressive in screenshots.
