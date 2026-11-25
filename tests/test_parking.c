/*
 * Smart Campus Parking System
 * test_parking.c - Unit tests for parking data model, state machine,
 *                  and nearest-slot allocation
 *
 * This file tests:
 *   - Lot initialization (normal, edge cases)
 *   - State machine transitions (legal and illegal)
 *   - Nearest-slot search (type filtering, emergency, full lot)
 *   - Counter accuracy
 *   - Slot access helpers
 *
 * HOW TO RUN:
 *   gcc -Wall -Wextra -std=c11 -Iinclude tests/test_parking.c src/parking.c src/utils.c -o test_parking.exe -lm
 *   test_parking.exe
 *
 * In simple terms: These are automated checks. Each test sets up
 * a scenario, runs a function, and verifies the result matches
 * what we expect. If anything is wrong, it prints FAIL with the
 * exact line number. This catches bugs BEFORE the demo.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "parking.h"
#include "utils.h"

/* ============================================================
 * MINIMAL TEST FRAMEWORK
 * ============================================================
 * We use simple macros instead of a heavy test library.
 *
 * In simple terms: A macro is code that the compiler copies
 * and pastes wherever you use it. TEST_ASSERT(condition) checks
 * if `condition` is true. If not, it prints which file and line
 * failed, so you know exactly where the bug is.
 * ============================================================ */

static int tests_run    = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(condition) do { \
    tests_run++; \
    if (!(condition)) { \
        printf("  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #condition); \
        tests_failed++; \
        return; \
    } else { \
        tests_passed++; \
    } \
} while(0)

#define TEST_ASSERT_EQ(actual, expected) do { \
    tests_run++; \
    if ((actual) != (expected)) { \
        printf("  FAIL [%s:%d]: Expected %d, got %d (%s)\n", \
               __FILE__, __LINE__, (int)(expected), (int)(actual), #actual); \
        tests_failed++; \
        return; \
    } else { \
        tests_passed++; \
    } \
} while(0)

#define RUN_TEST(test_func) do { \
    int before = tests_failed; \
    printf("  %-55s", #test_func); \
    test_func(); \
    if (tests_failed == before) printf("PASS\n"); \
    else printf("\n"); \
} while(0)

/* ============================================================
 * INITIALIZATION TESTS
 * ============================================================ */

static void test_init_normal(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, 20);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.total_slots, 20);
    /* All slots should be AVAILABLE initially */
    TEST_ASSERT_EQ(lot.count_available + lot.count_emergency + lot.count_out_of_service +
                   lot.count_occupied + lot.count_reserved, 20);
    /* At least some should be available (non-emergency) */
    TEST_ASSERT(lot.count_available > 0);
}

static void test_init_zero_slots(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, 0);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.total_slots, 0);
    TEST_ASSERT_EQ(lot.count_available, 0);
}

static void test_init_one_slot(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, 1);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.total_slots, 1);
}

static void test_init_max_slots(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, MAX_SLOTS);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.total_slots, MAX_SLOTS);
}

static void test_init_over_max(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, MAX_SLOTS + 1);
    TEST_ASSERT_EQ(r, PARK_ERR_INVALID_INPUT);
}

static void test_init_negative(void) {
    ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, -5);
    TEST_ASSERT_EQ(r, PARK_ERR_INVALID_INPUT);
}

static void test_init_null_lot(void) {
    ParkResult r = parking_lot_init(NULL, 20);
    TEST_ASSERT_EQ(r, PARK_ERR_INVALID_INPUT);
}

static void test_init_slot_ids_one_based(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 10);
    TEST_ASSERT_EQ(lot.slots[0].id, 1);
    TEST_ASSERT_EQ(lot.slots[9].id, 10);
}

static void test_init_all_slots_available_state(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_EQ(lot.slots[i].state, SLOT_AVAILABLE);
    }
}

/* ============================================================
 * STATE MACHINE TESTS
 * ============================================================ */

static void test_legal_transition_available_to_reserved(void) {
    TEST_ASSERT(is_valid_transition(SLOT_AVAILABLE, SLOT_RESERVED));
}

static void test_legal_transition_reserved_to_available(void) {
    TEST_ASSERT(is_valid_transition(SLOT_RESERVED, SLOT_AVAILABLE));
}

static void test_legal_transition_reserved_to_occupied(void) {
    TEST_ASSERT(is_valid_transition(SLOT_RESERVED, SLOT_OCCUPIED));
}

static void test_legal_transition_occupied_to_available(void) {
    TEST_ASSERT(is_valid_transition(SLOT_OCCUPIED, SLOT_AVAILABLE));
}

static void test_legal_transition_available_to_emergency(void) {
    TEST_ASSERT(is_valid_transition(SLOT_AVAILABLE, SLOT_EMERGENCY_RESERVED));
}

static void test_legal_transition_emergency_to_available(void) {
    TEST_ASSERT(is_valid_transition(SLOT_EMERGENCY_RESERVED, SLOT_AVAILABLE));
}

static void test_legal_transition_available_to_oos(void) {
    TEST_ASSERT(is_valid_transition(SLOT_AVAILABLE, SLOT_OUT_OF_SERVICE));
}

static void test_legal_transition_oos_to_available(void) {
    TEST_ASSERT(is_valid_transition(SLOT_OUT_OF_SERVICE, SLOT_AVAILABLE));
}

/* Illegal transitions */
static void test_legal_transition_available_to_occupied(void) {
    TEST_ASSERT(is_valid_transition(SLOT_AVAILABLE, SLOT_OCCUPIED));
}

static void test_illegal_occupied_to_emergency(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_OCCUPIED, SLOT_EMERGENCY_RESERVED));
}

static void test_illegal_occupied_to_reserved(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_OCCUPIED, SLOT_RESERVED));
}

static void test_illegal_reserved_to_oos(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_RESERVED, SLOT_OUT_OF_SERVICE));
}

static void test_illegal_reserved_to_emergency(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_RESERVED, SLOT_EMERGENCY_RESERVED));
}

static void test_illegal_self_transition(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_AVAILABLE, SLOT_AVAILABLE));
    TEST_ASSERT(!is_valid_transition(SLOT_OCCUPIED, SLOT_OCCUPIED));
}

static void test_illegal_oos_to_occupied(void) {
    TEST_ASSERT(!is_valid_transition(SLOT_OUT_OF_SERVICE, SLOT_OCCUPIED));
}

/* slot_transition() integration */
static void test_slot_transition_success(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    /* Find a non-emergency slot */
    int sid = -1;
    for (int i = 0; i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) { sid = lot.slots[i].id; break; }
    }
    TEST_ASSERT(sid > 0);

    int avail_before = lot.count_available;
    ParkResult r = slot_transition(&lot, sid, SLOT_RESERVED);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_RESERVED);
    TEST_ASSERT_EQ(lot.count_reserved, 1);
    TEST_ASSERT_EQ(lot.count_available, avail_before - 1);
}

static void test_slot_transition_illegal(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int sid = lot.slots[0].id;
    /* Self-transition is illegal. */
    ParkResult r = slot_transition(&lot, sid, SLOT_AVAILABLE);
    TEST_ASSERT_EQ(r, PARK_ERR_ILLEGAL_TRANSITION);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_AVAILABLE);
}

static void test_slot_transition_invalid_id(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    TEST_ASSERT_EQ(slot_transition(&lot, 0, SLOT_RESERVED), PARK_ERR_INVALID_SLOT_ID);
    TEST_ASSERT_EQ(slot_transition(&lot, 21, SLOT_RESERVED), PARK_ERR_INVALID_SLOT_ID);
    TEST_ASSERT_EQ(slot_transition(&lot, -1, SLOT_RESERVED), PARK_ERR_INVALID_SLOT_ID);
}

static void test_slot_transition_null_lot(void) {
    TEST_ASSERT_EQ(slot_transition(NULL, 1, SLOT_RESERVED), PARK_ERR_INVALID_INPUT);
}

static void test_full_lifecycle(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int sid = -1;
    for (int i = 0; i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) { sid = lot.slots[i].id; break; }
    }
    TEST_ASSERT(sid > 0);

    TEST_ASSERT_EQ(slot_transition(&lot, sid, SLOT_RESERVED), PARK_OK);
    TEST_ASSERT_EQ(slot_transition(&lot, sid, SLOT_OCCUPIED), PARK_OK);
    TEST_ASSERT_EQ(slot_transition(&lot, sid, SLOT_AVAILABLE), PARK_OK);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_AVAILABLE);
}

/* ============================================================
 * NEAREST SLOT SEARCH TESTS
 * ============================================================ */

static void test_nearest_slot_basic(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT(sid > 0);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT(s != NULL);
    TEST_ASSERT_EQ(s->state, SLOT_AVAILABLE);
    TEST_ASSERT(!s->is_emergency);
}

static void test_nearest_slot_full_lot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    /* Occupy all non-emergency slots */
    for (int i = 0; i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) {
            lot.slots[i].state = SLOT_OCCUPIED;
        } else {
            lot.slots[i].state = SLOT_EMERGENCY_RESERVED;
        }
    }
    parking_lot_recount(&lot);
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT_EQ(sid, -1);  /* No slot found */
}

static void test_nearest_slot_skips_emergency(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    /* Mark all non-emergency as occupied */
    for (int i = 0; i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);
    /* Normal search should NOT find emergency slots */
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT_EQ(sid, -1);
}

static void test_nearest_slot_emergency_search(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    /* Emergency search should ONLY find emergency slots */
    int sid = find_nearest_slot(&lot, VEHICLE_EMERGENCY, ZONE_A, true);
    if (sid > 0) {
        const ParkingSlot *s = get_slot_const(&lot, sid);
        TEST_ASSERT(s->is_emergency);
    }
    /* There should be emergency slots in a 40-slot lot */
    TEST_ASSERT(sid > 0);
}

static void test_nearest_slot_prefers_closer(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    /* Get the nearest CAR slot to Zone A entrance (0,0) */
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT(sid > 0);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT(s != NULL);
    /* It should be close to (0,0) - within zone A */
    int dist_sq = s->pos_x * s->pos_x + s->pos_y * s->pos_y;
    TEST_ASSERT(dist_sq < 50);  /* Should be close to entrance */
}

static void test_nearest_slot_zero_lot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 0);
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT_EQ(sid, -1);
}

static void test_nearest_slot_one_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 1);
    /* With 1 slot, it might be emergency or not depending on distribution */
    /* Just verify no crash */
    int sid = find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false);
    /* Result depends on whether the single slot is emergency */
    (void)sid;  /* No crash is the test */
    tests_run++; tests_passed++;
}

static void test_nearest_slot_null_lot(void) {
    int sid = find_nearest_slot(NULL, VEHICLE_CAR, ZONE_A, false);
    TEST_ASSERT_EQ(sid, -1);
}

/* ============================================================
 * SLOT ACCESS TESTS
 * ============================================================ */

static void test_get_slot_valid(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 10);
    TEST_ASSERT(get_slot(&lot, 1) != NULL);
    TEST_ASSERT(get_slot(&lot, 10) != NULL);
    TEST_ASSERT_EQ(get_slot(&lot, 1)->id, 1);
    TEST_ASSERT_EQ(get_slot(&lot, 10)->id, 10);
}

static void test_get_slot_invalid(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 10);
    TEST_ASSERT(get_slot(&lot, 0) == NULL);
    TEST_ASSERT(get_slot(&lot, 11) == NULL);
    TEST_ASSERT(get_slot(&lot, -1) == NULL);
    TEST_ASSERT(get_slot(NULL, 1) == NULL);
}

/* ============================================================
 * VEHICLE COMPATIBILITY TESTS
 * ============================================================ */

static void test_type_compat_same(void) {
    TEST_ASSERT(is_type_compatible(VEHICLE_CAR, VEHICLE_CAR));
    TEST_ASSERT(is_type_compatible(VEHICLE_SUV, VEHICLE_SUV));
    TEST_ASSERT(is_type_compatible(VEHICLE_MOTORCYCLE, VEHICLE_MOTORCYCLE));
    TEST_ASSERT(is_type_compatible(VEHICLE_ELECTRIC, VEHICLE_ELECTRIC));
    TEST_ASSERT(is_type_compatible(VEHICLE_EMERGENCY, VEHICLE_EMERGENCY));
}

static void test_type_compat_car_slot(void) {
    TEST_ASSERT(is_type_compatible(VEHICLE_CAR, VEHICLE_ELECTRIC));
    TEST_ASSERT(!is_type_compatible(VEHICLE_CAR, VEHICLE_SUV));
    TEST_ASSERT(!is_type_compatible(VEHICLE_CAR, VEHICLE_MOTORCYCLE));
}

static void test_type_compat_suv_slot(void) {
    TEST_ASSERT(is_type_compatible(VEHICLE_SUV, VEHICLE_CAR));
    TEST_ASSERT(is_type_compatible(VEHICLE_SUV, VEHICLE_ELECTRIC));
    TEST_ASSERT(!is_type_compatible(VEHICLE_SUV, VEHICLE_MOTORCYCLE));
}

static void test_type_compat_motorcycle_exclusive(void) {
    TEST_ASSERT(!is_type_compatible(VEHICLE_MOTORCYCLE, VEHICLE_CAR));
    TEST_ASSERT(!is_type_compatible(VEHICLE_MOTORCYCLE, VEHICLE_SUV));
    TEST_ASSERT(!is_type_compatible(VEHICLE_MOTORCYCLE, VEHICLE_ELECTRIC));
}

/* ============================================================
 * COUNTER TESTS
 * ============================================================ */

static void test_counters_after_transitions(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int initial_avail = lot.count_available;

    /* Find a non-emergency slot */
    int sid = -1;
    for (int i = 0; i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) { sid = lot.slots[i].id; break; }
    }
    TEST_ASSERT(sid > 0);

    slot_transition(&lot, sid, SLOT_RESERVED);
    TEST_ASSERT_EQ(lot.count_available, initial_avail - 1);
    TEST_ASSERT_EQ(lot.count_reserved, 1);

    slot_transition(&lot, sid, SLOT_OCCUPIED);
    TEST_ASSERT_EQ(lot.count_reserved, 0);
    TEST_ASSERT_EQ(lot.count_occupied, 1);

    slot_transition(&lot, sid, SLOT_AVAILABLE);
    TEST_ASSERT_EQ(lot.count_occupied, 0);
    TEST_ASSERT_EQ(lot.count_available, initial_avail);
}

static void test_recount_consistency(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 50);
    /* Manually mess with some states */
    for (int i = 0; i < 5 && i < lot.total_slots; i++) {
        if (!lot.slots[i].is_emergency) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);
    int total = lot.count_available + lot.count_occupied + lot.count_reserved +
                lot.count_emergency + lot.count_out_of_service;
    TEST_ASSERT_EQ(total, lot.total_slots);
}

/* ============================================================
 * STRING HELPERS TESTS
 * ============================================================ */

static void test_slot_state_strings(void) {
    TEST_ASSERT(strcmp(slot_state_str(SLOT_AVAILABLE), "AVAILABLE") == 0);
    TEST_ASSERT(strcmp(slot_state_str(SLOT_OCCUPIED), "OCCUPIED") == 0);
    TEST_ASSERT(strcmp(slot_state_str(SLOT_RESERVED), "RESERVED") == 0);
    TEST_ASSERT(strcmp(slot_state_str((SlotState)99), "UNKNOWN_STATE") == 0);
}

static void test_error_strings(void) {
    TEST_ASSERT(strcmp(park_result_str(PARK_OK), "OK") == 0);
    TEST_ASSERT(strcmp(park_result_str(PARK_ERR_PARKING_FULL), "PARKING_FULL") == 0);
    TEST_ASSERT(strcmp(park_result_str((ParkResult)99), "UNKNOWN_ERROR") == 0);
}

static void test_vehicle_type_strings(void) {
    TEST_ASSERT(strcmp(vehicle_type_str(VEHICLE_CAR), "CAR") == 0);
    TEST_ASSERT(strcmp(vehicle_type_str(VEHICLE_MOTORCYCLE), "MOTORCYCLE") == 0);
}

/* ============================================================
 * UTILS TESTS
 * ============================================================ */

static void test_safe_strcpy_normal(void) {
    char buf[20];
    size_t n = safe_strcpy(buf, sizeof(buf), "Hello");
    TEST_ASSERT_EQ((int)n, 5);
    TEST_ASSERT(strcmp(buf, "Hello") == 0);
}

static void test_safe_strcpy_truncate(void) {
    char buf[5];
    safe_strcpy(buf, sizeof(buf), "Hello World");
    TEST_ASSERT(buf[4] == '\0');  /* Must be null-terminated */
    TEST_ASSERT(strlen(buf) == 4);
}

static void test_safe_strcpy_null(void) {
    char buf[10];
    size_t n = safe_strcpy(buf, sizeof(buf), NULL);
    TEST_ASSERT_EQ((int)n, 0);
    TEST_ASSERT(buf[0] == '\0');
}

static void test_safe_strcpy_null_dest(void) {
    size_t n = safe_strcpy(NULL, 10, "test");
    TEST_ASSERT_EQ((int)n, 0);
}

static void test_validate_plate_valid(void) {
    TEST_ASSERT_EQ(validate_plate("KA-01-AB-1234"), PARK_OK);
    TEST_ASSERT_EQ(validate_plate("A"), PARK_OK);
    TEST_ASSERT_EQ(validate_plate("ABC123"), PARK_OK);
}

static void test_validate_plate_invalid(void) {
    TEST_ASSERT_EQ(validate_plate(NULL), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(validate_plate(""), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(validate_plate("ABCDEFGHIJKLMNOPQRSTUV"), PARK_ERR_INVALID_PLATE); /* 22 chars */
    TEST_ASSERT_EQ(validate_plate("AB@#$"), PARK_ERR_INVALID_PLATE);
}

/* ============================================================
 * DIRECT PARK (ENTRY) & EXIT TESTS
 * ============================================================ */

static void test_slot_park_allocation(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;

    int slot_id = -1;
    ParkResult r = slot_park(&lot, "KA-05-MJ-9999", VEHICLE_CAR, ZONE_A, &slot_id);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT(slot_id >= 1 && slot_id <= lot.total_slots);

    const ParkingSlot *s = get_slot_const(&lot, slot_id);
    TEST_ASSERT_EQ(s->state, SLOT_OCCUPIED);
    TEST_ASSERT(strcmp(s->occupied_plate, "KA-05-MJ-9999") == 0);
    TEST_ASSERT_EQ(lot.count_occupied, 1);
    TEST_ASSERT_EQ(lot.count_available, initial_avail - 1);
}

static void test_slot_park_duplicate_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);

    int sid1 = -1, sid2 = -1;
    ParkResult r1 = slot_park(&lot, "DUPLICATE-1", VEHICLE_CAR, ZONE_A, &sid1);
    TEST_ASSERT_EQ(r1, PARK_OK);

    /* Second attempt with exact same plate */
    ParkResult r2 = slot_park(&lot, "DUPLICATE-1", VEHICLE_CAR, ZONE_B, &sid2);
    TEST_ASSERT_EQ(r2, PARK_ERR_DUPLICATE_VEHICLE);
    TEST_ASSERT_EQ(lot.count_occupied, 1);
}

static void test_slot_park_invalid_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);

    int sid = -1;
    TEST_ASSERT_EQ(slot_park(&lot, NULL, VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_INPUT);
    TEST_ASSERT_EQ(slot_park(&lot, "", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(slot_park(&lot, "TOO-LONG-PLATE-NUMBER-12345", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(slot_park(&lot, "BAD#PLATE$", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
}

static void test_slot_park_invalid_inputs(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;

    TEST_ASSERT_EQ(slot_park(NULL, "VALID-1", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_INPUT);
    TEST_ASSERT_EQ(slot_park(&lot, "VALID-1", VEHICLE_CAR, ZONE_A, NULL), PARK_ERR_INVALID_INPUT);
    TEST_ASSERT_EQ(slot_park(&lot, "VALID-1", (VehicleType)99, ZONE_A, &sid), PARK_ERR_INVALID_INPUT);
    TEST_ASSERT_EQ(slot_park(&lot, "VALID-1", VEHICLE_CAR, (ParkingZone)99, &sid), PARK_ERR_INVALID_INPUT);
}

static void test_slot_park_full_parking(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 10);

    /* Fill all compatible slots */
    for (int i = 0; i < lot.total_slots; i++) {
        lot.slots[i].state = SLOT_OCCUPIED;
    }
    parking_lot_recount(&lot);

    int sid = -1;
    ParkResult r = slot_park(&lot, "FULL-TEST", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_ERR_PARKING_FULL);
}

static void test_slot_park_first_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    /* First slot should be available and closest to entrance of Zone A */
    int sid = -1;
    ParkResult r = slot_park(&lot, "FIRST-SLOT", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(sid, 1);
}

static void test_slot_park_last_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    /* Fill all slots except the last non-emergency slot */
    int last_avail_id = -1;
    for (int i = lot.total_slots - 1; i >= 0; i--) {
        if (!lot.slots[i].is_emergency) {
            last_avail_id = lot.slots[i].id;
            break;
        }
    }
    TEST_ASSERT(last_avail_id > 0);

    for (int i = 0; i < lot.total_slots; i++) {
        if (lot.slots[i].id != last_avail_id && !lot.slots[i].is_emergency) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);

    int sid = -1;
    ParkResult r = slot_park(&lot, "LAST-SLOT", VEHICLE_CAR, ZONE_D, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(sid, last_avail_id);
}

static void test_slot_park_incompatible_type(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    /* Fill only the motorcycle slots */
    for (int i = 0; i < lot.total_slots; i++) {
        if (lot.slots[i].vehicle_type == VEHICLE_MOTORCYCLE) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);

    /* Attempting to park a motorcycle should return PARK_ERR_PARKING_FULL
     * because motorcycles cannot use CAR/SUV/ELECTRIC slots */
    int sid = -1;
    ParkResult r = slot_park(&lot, "BIKE-99", VEHICLE_MOTORCYCLE, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_ERR_PARKING_FULL);
}

static void test_slot_exit_success(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    int sid = -1;
    slot_park(&lot, "EXIT-ME", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT(sid > 0);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_OCCUPIED);

    ParkResult er = slot_exit_by_id(&lot, sid);
    TEST_ASSERT_EQ(er, PARK_OK);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT_EQ(s->state, SLOT_AVAILABLE);
    TEST_ASSERT_EQ(s->occupied_plate[0], '\0');
    TEST_ASSERT_EQ(s->entry_time, 0);
    TEST_ASSERT_EQ(lot.count_occupied, 0);
}

static void test_slot_exit_by_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    int sid = -1;
    slot_park(&lot, "FIND-PLATE-1", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT(sid > 0);

    int freed_id = -1;
    ParkResult er = slot_exit_by_plate(&lot, "FIND-PLATE-1", &freed_id);
    TEST_ASSERT_EQ(er, PARK_OK);
    TEST_ASSERT_EQ(freed_id, sid);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_AVAILABLE);
}

static void test_slot_exit_not_found(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    /* Try exiting a slot that is currently AVAILABLE */
    TEST_ASSERT_EQ(slot_exit_by_id(&lot, 1), PARK_ERR_VEHICLE_NOT_FOUND);

    /* Try exiting a plate that does not exist */
    int freed_id = -1;
    TEST_ASSERT_EQ(slot_exit_by_plate(&lot, "NOT-EXISTING", &freed_id), PARK_ERR_VEHICLE_NOT_FOUND);
}

static void test_slot_exit_invalid_slot_id(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    TEST_ASSERT_EQ(slot_exit_by_id(&lot, 0), PARK_ERR_INVALID_SLOT_ID);
    TEST_ASSERT_EQ(slot_exit_by_id(&lot, 21), PARK_ERR_INVALID_SLOT_ID);
    TEST_ASSERT_EQ(slot_exit_by_id(&lot, -1), PARK_ERR_INVALID_SLOT_ID);
    TEST_ASSERT_EQ(slot_exit_by_id(NULL, 1), PARK_ERR_INVALID_INPUT);
}

static void test_slot_distance_and_category(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);

    const ParkingSlot *s1 = get_slot_const(&lot, 1);
    TEST_ASSERT(s1 != NULL);
    int d = slot_distance_meters(s1);
    TEST_ASSERT(d >= 5);  /* Positive physical distance */

    TEST_ASSERT(strcmp(vehicle_category_str(VEHICLE_MOTORCYCLE), "2W") == 0);
    TEST_ASSERT(strcmp(vehicle_category_str(VEHICLE_CAR), "4W") == 0);
    TEST_ASSERT(strcmp(vehicle_category_str(VEHICLE_SUV), "4W") == 0);
    TEST_ASSERT(strcmp(vehicle_category_str(VEHICLE_ELECTRIC), "4W") == 0);
    TEST_ASSERT(strcmp(vehicle_category_str(VEHICLE_EMERGENCY), "EMERGENCY") == 0);
}

/* ============================================================
 * PHASE 1 MANDATORY TESTS
 * ============================================================ */

static void test_normal_2w_allocation(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    ParkResult r = slot_park(&lot, "KA-01-2W-1111", VEHICLE_MOTORCYCLE, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT(sid > 0);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT_EQ(s->state, SLOT_OCCUPIED);
    TEST_ASSERT(strcmp(vehicle_category_str(s->vehicle_type), "2W") == 0);
    TEST_ASSERT(strcmp(s->occupied_plate, "KA-01-2W-1111") == 0);
}

static void test_normal_4w_allocation(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    ParkResult r = slot_park(&lot, "KA-01-4W-2222", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT(sid > 0);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT_EQ(s->state, SLOT_OCCUPIED);
    TEST_ASSERT(strcmp(vehicle_category_str(s->vehicle_type), "4W") == 0);
    TEST_ASSERT(strcmp(s->occupied_plate, "KA-01-4W-2222") == 0);
}

static void test_nearest_compatible_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid1 = -1, sid2 = -1;
    slot_park(&lot, "CAR-NEAR-1", VEHICLE_CAR, ZONE_A, &sid1);
    slot_park(&lot, "CAR-NEAR-2", VEHICLE_CAR, ZONE_A, &sid2);
    TEST_ASSERT(sid1 > 0 && sid2 > 0);
    TEST_ASSERT(sid1 != sid2);
    const ParkingSlot *s1 = get_slot_const(&lot, sid1);
    const ParkingSlot *s2 = get_slot_const(&lot, sid2);
    TEST_ASSERT(slot_distance_meters(s1) <= slot_distance_meters(s2));
}

static void test_first_available_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int sid = -1;
    ParkResult r = slot_park(&lot, "FIRST-SLOT", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(sid, 1);
}

static void test_last_available_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int last_id = -1;
    for (int i = lot.total_slots - 1; i >= 0; i--) {
        if (!lot.slots[i].is_emergency) { last_id = lot.slots[i].id; break; }
    }
    TEST_ASSERT(last_id > 0);
    for (int i = 0; i < lot.total_slots; i++) {
        if (lot.slots[i].id != last_id && !lot.slots[i].is_emergency) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);
    int sid = -1;
    ParkResult r = slot_park(&lot, "LAST-SLOT", VEHICLE_CAR, ZONE_D, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(sid, last_id);
}

static void test_full_parking(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 10);
    for (int i = 0; i < lot.total_slots; i++) {
        lot.slots[i].state = SLOT_OCCUPIED;
    }
    parking_lot_recount(&lot);
    int sid = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "FULL-PLATE", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_PARKING_FULL);
}

static void test_no_compatible_vehicle_type_slot(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    for (int i = 0; i < lot.total_slots; i++) {
        if (lot.slots[i].vehicle_type == VEHICLE_MOTORCYCLE) {
            lot.slots[i].state = SLOT_OCCUPIED;
        }
    }
    parking_lot_recount(&lot);
    int sid = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "BIKE-ERR", VEHICLE_MOTORCYCLE, ZONE_A, &sid), PARK_ERR_PARKING_FULL);
}

static void test_duplicate_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid1 = -1, sid2 = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "DUP-PLATE", VEHICLE_CAR, ZONE_A, &sid1), PARK_OK);
    TEST_ASSERT_EQ(slot_park(&lot, "DUP-PLATE", VEHICLE_CAR, ZONE_B, &sid2), PARK_ERR_DUPLICATE_VEHICLE);
}

static void test_empty_invalid_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(slot_park(&lot, NULL, VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_INPUT);
    TEST_ASSERT_EQ(slot_park(&lot, "BAD#@!", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
}

static void test_overlong_plate(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "PLATE-LONGER-THAN-TWENTY-CHARS", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
}

static void test_plate_boundary_max_minus_one(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;
    int sid = -1;
    /* 19 chars = max - 1 */
    ParkResult r = slot_park(&lot, "1234567890123456789", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.count_occupied, 1);
    TEST_ASSERT_EQ(lot.count_available, initial_avail - 1);
}

static void test_plate_boundary_max(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;
    int sid = -1;
    /* 20 chars = max */
    ParkResult r = slot_park(&lot, "12345678901234567890", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_OK);
    TEST_ASSERT_EQ(lot.count_occupied, 1);
    TEST_ASSERT_EQ(lot.count_available, initial_avail - 1);
}

static void test_plate_boundary_max_plus_one(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;
    int sid = -1;
    /* 21 chars = max + 1 */
    ParkResult r = slot_park(&lot, "123456789012345678901", VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_ERR_INVALID_PLATE);
    /* Ensure state is unchanged */
    TEST_ASSERT_EQ(lot.count_occupied, 0);
    TEST_ASSERT_EQ(lot.count_available, initial_avail);
}

static void test_plate_boundary_1000_chars(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;
    int sid = -1;

    char long_plate[1001];
    memset(long_plate, 'A', 1000);
    long_plate[1000] = '\0';

    ParkResult r = slot_park(&lot, long_plate, VEHICLE_CAR, ZONE_A, &sid);
    TEST_ASSERT_EQ(r, PARK_ERR_INVALID_PLATE);
    /* Ensure state is unchanged */
    TEST_ASSERT_EQ(lot.count_occupied, 0);
    TEST_ASSERT_EQ(lot.count_available, initial_avail);
}

static void test_plate_whitespace_only(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int initial_avail = lot.count_available;
    int sid = -1;

    TEST_ASSERT_EQ(slot_park(&lot, "   ", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(slot_park(&lot, " ", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    TEST_ASSERT_EQ(slot_park(&lot, "     ", VEHICLE_CAR, ZONE_A, &sid), PARK_ERR_INVALID_PLATE);
    /* Ensure state is unchanged */
    TEST_ASSERT_EQ(lot.count_occupied, 0);
    TEST_ASSERT_EQ(lot.count_available, initial_avail);
}

static void test_unknown_vehicle_exit(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int freed = -1;
    TEST_ASSERT_EQ(slot_exit_by_plate(&lot, "NOT-HERE", &freed), PARK_ERR_VEHICLE_NOT_FOUND);
}

static void test_successful_exit(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int sid = -1;
    slot_park(&lot, "EXIT-TEST", VEHICLE_CAR, ZONE_A, &sid);
    int freed = -1;
    TEST_ASSERT_EQ(slot_exit_by_plate(&lot, "EXIT-TEST", &freed), PARK_OK);
    TEST_ASSERT_EQ(freed, sid);
}

static void test_slot_becomes_available_after_exit(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 20);
    int sid = -1;
    slot_park(&lot, "AVAIL-TEST", VEHICLE_CAR, ZONE_A, &sid);
    slot_exit_by_id(&lot, sid);
    const ParkingSlot *s = get_slot_const(&lot, sid);
    TEST_ASSERT_EQ(s->state, SLOT_AVAILABLE);
    TEST_ASSERT_EQ(s->occupied_plate[0], '\0');
    TEST_ASSERT_EQ(s->entry_time, 0);
}

static void test_state_counters_remain_correct(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int s1 = -1, s2 = -1, s3 = -1;
    slot_park(&lot, "C1", VEHICLE_CAR, ZONE_A, &s1);
    slot_park(&lot, "C2", VEHICLE_CAR, ZONE_A, &s2);
    slot_park(&lot, "B1", VEHICLE_MOTORCYCLE, ZONE_A, &s3);
    TEST_ASSERT_EQ(lot.count_occupied, 3);
    TEST_ASSERT_EQ(lot.count_available, 40 - 3);

    slot_exit_by_plate(&lot, "C1", NULL);
    TEST_ASSERT_EQ(lot.count_occupied, 2);
    TEST_ASSERT_EQ(lot.count_available, 40 - 2);

    int manual_occ = 0, manual_avail = 0;
    for (int i = 0; i < lot.total_slots; i++) {
        if (lot.slots[i].state == SLOT_OCCUPIED) manual_occ++;
        if (lot.slots[i].state == SLOT_AVAILABLE) manual_avail++;
    }
    TEST_ASSERT_EQ(lot.count_occupied, manual_occ);
    TEST_ASSERT_EQ(lot.count_available, manual_avail);
}

/* ============================================================
 * MAIN TEST RUNNER
 * ============================================================ */


static void test_normalize_plate(void) {
    char out[MAX_PLATE_LEN];
    TEST_ASSERT_EQ(normalize_plate(" rj 02-ab 1234 ", out, sizeof(out)), PARK_OK);
    TEST_ASSERT(strcmp(out, "RJ02-AB1234") == 0);
}

static void test_reservation_lifecycle(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    TEST_ASSERT_EQ(slot_reserve(&lot, "RJ 02 AB 1234", VEHICLE_CAR, ZONE_A, time(NULL) + 600, &sid), PARK_OK);
    TEST_ASSERT(sid > 0);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_RESERVED);
    TEST_ASSERT(strcmp(get_slot(&lot, sid)->reserved_plate, "RJ02AB1234") == 0);
    int checked = -1;
    TEST_ASSERT_EQ(slot_check_in_reserved(&lot, "rj02ab1234", &checked), PARK_OK);
    TEST_ASSERT_EQ(checked, sid);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_OCCUPIED);
    TEST_ASSERT(strcmp(get_slot(&lot, sid)->occupied_plate, "RJ02AB1234") == 0);
}

static void test_reservation_expiry(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid = -1;
    TEST_ASSERT_EQ(slot_reserve(&lot, "EXP-123", VEHICLE_CAR, ZONE_A, time(NULL) - 1, &sid), PARK_OK);
    TEST_ASSERT_EQ(release_expired_reservations(&lot, time(NULL)), 1);
    TEST_ASSERT_EQ(get_slot(&lot, sid)->state, SLOT_AVAILABLE);
}

static void test_plate_duplicate_is_case_space_insensitive(void) {
    ParkingLot lot;
    parking_lot_init(&lot, 40);
    int sid1 = -1, sid2 = -1;
    TEST_ASSERT_EQ(slot_park(&lot, "RJ 02 AB 1234", VEHICLE_CAR, ZONE_A, &sid1), PARK_OK);
    TEST_ASSERT_EQ(slot_park(&lot, "rj02ab1234", VEHICLE_CAR, ZONE_B, &sid2), PARK_ERR_DUPLICATE_VEHICLE);
}

int main(void) {
    printf("\n========================================\n");
    printf(" Smart Campus Parking - Phase 1 Tests\n");
    printf("========================================\n\n");

    printf("[Initialization Tests]\n");
    RUN_TEST(test_init_normal);
    RUN_TEST(test_init_zero_slots);
    RUN_TEST(test_init_one_slot);
    RUN_TEST(test_init_max_slots);
    RUN_TEST(test_init_over_max);
    RUN_TEST(test_init_negative);
    RUN_TEST(test_init_null_lot);
    RUN_TEST(test_init_slot_ids_one_based);
    RUN_TEST(test_init_all_slots_available_state);

    printf("\n[State Machine Tests]\n");
    RUN_TEST(test_legal_transition_available_to_reserved);
    RUN_TEST(test_legal_transition_reserved_to_available);
    RUN_TEST(test_legal_transition_reserved_to_occupied);
    RUN_TEST(test_legal_transition_occupied_to_available);
    RUN_TEST(test_legal_transition_available_to_emergency);
    RUN_TEST(test_legal_transition_emergency_to_available);
    RUN_TEST(test_legal_transition_available_to_oos);
    RUN_TEST(test_legal_transition_oos_to_available);
    RUN_TEST(test_legal_transition_available_to_occupied);

    printf("\n[Illegal Transition Tests]\n");
    RUN_TEST(test_illegal_occupied_to_emergency);
    RUN_TEST(test_illegal_occupied_to_reserved);
    RUN_TEST(test_illegal_reserved_to_oos);
    RUN_TEST(test_illegal_reserved_to_emergency);
    RUN_TEST(test_illegal_self_transition);
    RUN_TEST(test_illegal_oos_to_occupied);

    printf("\n[Transition Integration Tests]\n");
    RUN_TEST(test_slot_transition_success);
    RUN_TEST(test_slot_transition_illegal);
    RUN_TEST(test_slot_transition_invalid_id);
    RUN_TEST(test_slot_transition_null_lot);
    RUN_TEST(test_full_lifecycle);

    printf("\n[Nearest Slot Search Tests]\n");
    RUN_TEST(test_nearest_slot_basic);
    RUN_TEST(test_nearest_slot_full_lot);
    RUN_TEST(test_nearest_slot_skips_emergency);
    RUN_TEST(test_nearest_slot_emergency_search);
    RUN_TEST(test_nearest_slot_prefers_closer);
    RUN_TEST(test_nearest_slot_zero_lot);
    RUN_TEST(test_nearest_slot_one_slot);
    RUN_TEST(test_nearest_slot_null_lot);

    printf("\n[Slot Access Tests]\n");
    RUN_TEST(test_get_slot_valid);
    RUN_TEST(test_get_slot_invalid);

    printf("\n[Vehicle Compatibility Tests]\n");
    RUN_TEST(test_type_compat_same);
    RUN_TEST(test_type_compat_car_slot);
    RUN_TEST(test_type_compat_suv_slot);
    RUN_TEST(test_type_compat_motorcycle_exclusive);

    printf("\n[Counter Tests]\n");
    RUN_TEST(test_counters_after_transitions);
    RUN_TEST(test_recount_consistency);

    printf("\n[String Helper Tests]\n");
    RUN_TEST(test_slot_state_strings);
    RUN_TEST(test_error_strings);
    RUN_TEST(test_vehicle_type_strings);

    printf("\n[Utils Tests]\n");
    RUN_TEST(test_safe_strcpy_normal);
    RUN_TEST(test_safe_strcpy_truncate);
    RUN_TEST(test_safe_strcpy_null);
    RUN_TEST(test_safe_strcpy_null_dest);
    RUN_TEST(test_validate_plate_valid);
    RUN_TEST(test_validate_plate_invalid);
    RUN_TEST(test_normalize_plate);

    printf("\n[Direct Park & Exit Tests]\n");
    RUN_TEST(test_slot_park_allocation);
    RUN_TEST(test_slot_park_duplicate_plate);
    RUN_TEST(test_slot_park_invalid_plate);
    RUN_TEST(test_slot_park_invalid_inputs);
    RUN_TEST(test_slot_park_full_parking);
    RUN_TEST(test_slot_park_first_slot);
    RUN_TEST(test_slot_park_last_slot);
    RUN_TEST(test_slot_park_incompatible_type);
    RUN_TEST(test_slot_exit_success);
    RUN_TEST(test_slot_exit_by_plate);
    RUN_TEST(test_slot_exit_not_found);
    RUN_TEST(test_slot_exit_invalid_slot_id);
    RUN_TEST(test_slot_distance_and_category);

    printf("\n[Phase 1 Mandatory Specification Tests]\n");
    RUN_TEST(test_normal_2w_allocation);
    RUN_TEST(test_normal_4w_allocation);
    RUN_TEST(test_nearest_compatible_slot);
    RUN_TEST(test_first_available_slot);
    RUN_TEST(test_last_available_slot);
    RUN_TEST(test_full_parking);
    RUN_TEST(test_no_compatible_vehicle_type_slot);
    RUN_TEST(test_duplicate_plate);
    RUN_TEST(test_empty_invalid_plate);
    RUN_TEST(test_overlong_plate);
    RUN_TEST(test_plate_boundary_max_minus_one);
    RUN_TEST(test_plate_boundary_max);
    RUN_TEST(test_plate_boundary_max_plus_one);
    RUN_TEST(test_plate_boundary_1000_chars);
    RUN_TEST(test_plate_whitespace_only);
    RUN_TEST(test_unknown_vehicle_exit);
    RUN_TEST(test_successful_exit);
    RUN_TEST(test_slot_becomes_available_after_exit);
    RUN_TEST(test_state_counters_remain_correct);

    printf("\n[Campus Reservation Tests]\n");
    RUN_TEST(test_reservation_lifecycle);
    RUN_TEST(test_reservation_expiry);
    RUN_TEST(test_plate_duplicate_is_case_space_insensitive);

    printf("\n========================================\n");
    printf(" Results: %d tests, %d passed, %d failed\n",
           tests_run, tests_passed, tests_failed);
    printf("========================================\n\n");

    return tests_failed > 0 ? 1 : 0;
}
