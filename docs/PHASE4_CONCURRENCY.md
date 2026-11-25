# Phase 4 - Concurrency and allocation safety

The parking engine now serializes compound state-changing operations with a C11 atomic lock.
This protects the important check/find/claim sequence used by direct parking and reservations.

Protected operations include:
- direct park allocation
- reservation allocation
- reserved-vehicle check-in
- reservation cancellation
- vehicle exit
- reservation expiry cleanup
- explicit slot state transitions

Why this matters: even if multiple callers inspect the same last available slot at nearly the same time,
only one caller can complete the allocation. The others re-check the parking state after acquiring the
lock and receive PARKING_FULL instead of claiming the same slot.

Stress test: `tests/test_concurrency.c` starts 100 threads that compete for exactly one compatible slot.
Expected result: 1 success, 99 PARKING_FULL, 0 other errors, and exactly 1 RESERVED slot.

On Windows, run `test_concurrency.bat` from the project root after keeping the existing `toolchain` folder.
