# Phase 7 - Operator Slot Management and Integration Cleanup

Phase 7 adds operator-only parking-capacity management without changing the student reservation workflow.

## Added
- `GET /api/health` for lightweight backend health/capacity information.
- `POST /api/operator/slot-service` for operator-only slot disable/enable.
- Operators can disable only `AVAILABLE` slots.
- Operators can enable only `OUT_OF_SERVICE` slots.
- Disabled slots remain excluded from allocation/reservation and are persisted by the existing state persistence layer.
- Operator controls appear on available/out-of-service slot cards after login.

## Safety rules
- Occupied or reserved slots cannot be disabled.
- Student/public users cannot call slot-management actions.
- Public slot data remains plate-private; plate details require an operator session.

## Verification
- Existing core suite: 253/253 passing.
- Queue regression suite: passing.
- Management regression: disable -> excluded from allocation -> enable, with counter checks.
- `server.c` compiles and frontend JavaScript passes syntax validation.
