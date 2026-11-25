# Phase 6 - Operator Access and Dashboard

## Purpose
Student-facing actions remain public: view availability, reserve/cancel a reservation, join/leave/check the waiting queue.
Gate operations now require an operator session: direct vehicle entry, reservation check-in, vehicle exit, quick exit, full queue listing, and operator dashboard.

## Demo login
- Username: `operator`
- Password: `campus123`

For a different local credential before starting the server, set:
- `PARKING_OPERATOR_USER`
- `PARKING_OPERATOR_PASSWORD`

## Security boundary
The browser receives a short-lived in-memory operator token after successful login and sends it in `X-Operator-Token` for protected API calls. The token is lost when the C server restarts and is stored only in browser `sessionStorage`.

Public `/api/slots` does not expose occupied/reserved vehicle plates. Plate-level active vehicle and queue information is returned only by the protected operator dashboard endpoint.

## Protected endpoints
- `GET /api/operator/dashboard`
- `POST /api/park`
- `POST /api/checkin`
- `POST /api/exit`
- `GET /api/queue`

## Public/student endpoints
- `GET /api/status`
- `GET /api/slots` (plates hidden)
- `POST /api/reserve`
- `POST /api/reservation/cancel`
- `POST /api/queue/join`
- `POST /api/queue/leave`
- `POST /api/queue/status`

This is suitable for the campus project/demo. For a production deployment, replace the single local operator credential with institutional identity/authentication and HTTPS.
