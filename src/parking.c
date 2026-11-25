/*
 * Smart Campus Parking System
 * parking.c - Core parking engine implementation
 *
 * This file implements:
 *   - Parking lot initialization with zones and slot types
 *   - State machine transitions with validation
 *   - Nearest-compatible-slot search algorithm
 *   - Lot counter management
 */

#include "parking.h"
#include <string.h>  /* memset */
#include <math.h>
#include <stdatomic.h>

/* Phase 4: serialize compound parking mutations (check/find/claim). */
static atomic_flag g_parking_lock = ATOMIC_FLAG_INIT;
static void parking_lock(void) { while (atomic_flag_test_and_set_explicit(&g_parking_lock, memory_order_acquire)) { } }
static void parking_unlock(void) { atomic_flag_clear_explicit(&g_parking_lock, memory_order_release); }

/* ============================================================
 * STATE STRINGS
 * ============================================================ */
static const char *STATE_STRINGS[] = {
    "AVAILABLE",
    "RESERVED",
    "OCCUPIED",
    "EMERGENCY_RESERVED",
    "OUT_OF_SERVICE"
};

static const char *ZONE_STRINGS[] = {
    "ZONE_A",
    "ZONE_B",
    "ZONE_C",
    "ZONE_D"
};

const char *slot_state_str(SlotState state) {
    if (state < 0 || state >= SLOT_STATE_COUNT) {
        return "UNKNOWN_STATE";
    }
    return STATE_STRINGS[state];
}

const char *zone_str(ParkingZone zone) {
    if (zone < 0 || zone >= ZONE_COUNT) {
        return "UNKNOWN_ZONE";
    }
    return ZONE_STRINGS[zone];
}

/* ============================================================
 * STATE MACHINE TRANSITION TABLE
 * ============================================================
 * This is the heart of the parking state machine.
 *
 * We use a 2D boolean array where:
 *   TRANSITION_TABLE[from_state][to_state] = true means legal
 *
 * In simple terms: Instead of a giant if/else chain, we use
 * a lookup table. To check if going from AVAILABLE to
 * AVAILABLE -> RESERVED and AVAILABLE -> OCCUPIED are both
 * legal because the campus supports advance reservation and walk-in entry.
 * ============================================================ */
static const bool TRANSITION_TABLE[SLOT_STATE_COUNT][SLOT_STATE_COUNT] = {
    /* FROM \ TO          AVAIL   RESV    OCCUP   EMERG   OOS   */
    /* AVAILABLE       */ {false, true,   true,   true,   true  },
    /* RESERVED        */ {true,  false,  true,   false,  false },
    /* OCCUPIED        */ {true,  false,  false,  false,  false },
    /* EMERGENCY_RESV  */ {true,  false,  false,  false,  false },
    /* OUT_OF_SERVICE  */ {true,  false,  false,  false,  false },
};

bool is_valid_transition(SlotState from, SlotState to) {
    if (from < 0 || from >= SLOT_STATE_COUNT) return false;
    if (to   < 0 || to   >= SLOT_STATE_COUNT) return false;
    return TRANSITION_TABLE[from][to];
}

/* ============================================================
 * ZONE ENTRANCE REFERENCE POINTS
 * ============================================================
 * Each zone has a "reference point" (like the entrance).
 * We calculate distance from this point to find the
 * "nearest" available slot.
 *
 * Layout concept (10x10 grid per zone):
 *   Zone A: top-left      (entrance at 0,0)
 *   Zone B: top-right     (entrance at 10,0)
 *   Zone C: bottom-left   (entrance at 0,10)
 *   Zone D: bottom-right  (entrance at 10,10)
 * ============================================================ */
static const int ZONE_ENTRANCE_X[ZONE_COUNT] = { 0, 10,  0, 10 };
static const int ZONE_ENTRANCE_Y[ZONE_COUNT] = { 0,  0, 10, 10 };

/* Zone base offsets for slot positioning */
static const int ZONE_BASE_X[ZONE_COUNT] = { 0, 10, 0, 10 };
static const int ZONE_BASE_Y[ZONE_COUNT] = { 0,  0, 10, 10 };

/* ============================================================
 * VEHICLE TYPE COMPATIBILITY
 * ============================================================
 * Determines whether a vehicle can physically fit in a slot.
 *
 * Rules:
 *   - CAR slot fits: CAR, ELECTRIC
 *   - MOTORCYCLE slot fits: MOTORCYCLE only
 *   - SUV slot fits: SUV, CAR, ELECTRIC
 *   - ELECTRIC slot fits: ELECTRIC, CAR (has charger)
 *   - EMERGENCY slot fits: EMERGENCY vehicles only (normal flow)
 *
 * In simple terms: A motorcycle can't park in an SUV space
 * (too small to find), and an SUV can't squeeze into a
 * motorcycle space. Electric cars can use regular car spaces,
 * and regular cars can use the larger SUV spaces.
 * ============================================================ */
bool is_type_compatible(VehicleType slot_type, VehicleType vehicle_type) {
    if (slot_type == vehicle_type) return true;

    switch (slot_type) {
        case VEHICLE_CAR:
            return (vehicle_type == VEHICLE_ELECTRIC);
        case VEHICLE_SUV:
            return (vehicle_type == VEHICLE_CAR || vehicle_type == VEHICLE_ELECTRIC);
        case VEHICLE_ELECTRIC:
            return (vehicle_type == VEHICLE_CAR);
        case VEHICLE_MOTORCYCLE:
            return false;  /* Only motorcycles */
        case VEHICLE_EMERGENCY:
            return false;  /* Only emergency vehicles */
        default:
            return false;
    }
}

/* ============================================================
 * PARKING LOT INITIALIZATION
 * ============================================================ */
ParkResult parking_lot_init(ParkingLot *lot, int total_slots) {
    if (lot == NULL) {
        return PARK_ERR_INVALID_INPUT;
    }
    if (total_slots < 0 || total_slots > MAX_SLOTS) {
        return PARK_ERR_INVALID_INPUT;
    }

    /* Zero out everything first */
    memset(lot, 0, sizeof(ParkingLot));
    lot->total_slots = total_slots;

    if (total_slots == 0) {
        /* Valid edge case: empty lot */
        return PARK_OK;
    }

    /*
     * Distribute slots across zones and assign vehicle types.
     *
     * Distribution strategy:
     *   ~40% CAR, ~20% SUV, ~20% MOTORCYCLE, ~15% ELECTRIC, ~5% EMERGENCY
     *
     * We also mark a couple of slots per zone as emergency-designated.
     */
    int slots_per_zone = total_slots / ZONE_COUNT;
    int remainder = total_slots % ZONE_COUNT;

    int slot_index = 0;

    for (int z = 0; z < ZONE_COUNT; z++) {
        /* Distribute remainder slots to first zones */
        int zone_slots = slots_per_zone + (z < remainder ? 1 : 0);

        /* Arrange slots in a grid within the zone */
        int cols = 5;  /* 5 columns per zone row */
        if (cols > zone_slots) cols = zone_slots;

        for (int s = 0; s < zone_slots && slot_index < total_slots; s++) {
            ParkingSlot *slot = &lot->slots[slot_index];

            slot->id    = slot_index + 1;  /* 1-based IDs */
            slot->state = SLOT_AVAILABLE;
            slot->zone  = (ParkingZone)z;

            /* Position within zone grid */
            if (cols > 0) {
                slot->pos_x = ZONE_BASE_X[z] + (s % cols);
                slot->pos_y = ZONE_BASE_Y[z] + (s / cols);
            } else {
                slot->pos_x = ZONE_BASE_X[z];
                slot->pos_y = ZONE_BASE_Y[z];
            }

            /* Assign vehicle type based on distribution */
            int pct = (slot_index * 100) / total_slots;
            if (pct < 40) {
                slot->vehicle_type = VEHICLE_CAR;
            } else if (pct < 60) {
                slot->vehicle_type = VEHICLE_SUV;
            } else if (pct < 80) {
                slot->vehicle_type = VEHICLE_MOTORCYCLE;
            } else if (pct < 95) {
                slot->vehicle_type = VEHICLE_ELECTRIC;
            } else {
                slot->vehicle_type = VEHICLE_EMERGENCY;
                slot->is_emergency = true;
            }

            /* Mark last 2 slots in each zone as emergency-designated
             * (if not already emergency type) */
            if (zone_slots >= 4 && s >= zone_slots - 2) {
                slot->is_emergency = true;
                if (slot->vehicle_type != VEHICLE_EMERGENCY) {
                    /* Keep the compatible type but mark as emergency */
                    slot->vehicle_type = VEHICLE_EMERGENCY;
                }
            }

            /* Clear occupancy fields */
            slot->reserved_plate[0] = '\0';
            slot->reservation_expiry = 0;
            slot->occupied_plate[0] = '\0';
            slot->entry_time      = 0;

            slot_index++;
        }
    }

    /* Calculate initial counters */
    parking_lot_recount(lot);

    return PARK_OK;
}

/* ============================================================
 * COUNTER RECALCULATION
 * ============================================================ */
void parking_lot_recount(ParkingLot *lot) {
    if (lot == NULL) return;

    lot->count_available      = 0;
    lot->count_occupied       = 0;
    lot->count_reserved       = 0;
    lot->count_emergency      = 0;
    lot->count_out_of_service = 0;

    for (int i = 0; i < lot->total_slots; i++) {
        switch (lot->slots[i].state) {
            case SLOT_AVAILABLE:          lot->count_available++;      break;
            case SLOT_RESERVED:           lot->count_reserved++;       break;
            case SLOT_OCCUPIED:           lot->count_occupied++;       break;
            case SLOT_EMERGENCY_RESERVED: lot->count_emergency++;      break;
            case SLOT_OUT_OF_SERVICE:     lot->count_out_of_service++; break;
            default: break;
        }
    }
}

/* ============================================================
 * SLOT ACCESS HELPERS
 * ============================================================ */
ParkingSlot *get_slot(ParkingLot *lot, int slot_id) {
    if (lot == NULL) return NULL;
    if (slot_id < 1 || slot_id > lot->total_slots) return NULL;
    return &lot->slots[slot_id - 1];  /* Convert 1-based to 0-based */
}

const ParkingSlot *get_slot_const(const ParkingLot *lot, int slot_id) {
    if (lot == NULL) return NULL;
    if (slot_id < 1 || slot_id > lot->total_slots) return NULL;
    return &lot->slots[slot_id - 1];
}

/* ============================================================
 * STATE TRANSITION
 * ============================================================
 * This function enforces the state machine. It:
 *   1. Validates the slot ID
 *   2. Checks if the transition is legal
 *   3. Updates the state
 *   4. Adjusts counters
 *
 * In simple terms: Before changing a slot's state, we ask
 * the transition table "is this change allowed?" If not,
 * we refuse and return an error. This prevents impossible
 * invalid state changes while supporting both reservations
 * and direct campus entry.
 * ============================================================ */

/* Helper: subtract 1 from the counter for the given state */
static void decrement_counter(ParkingLot *lot, SlotState state) {
    switch (state) {
        case SLOT_AVAILABLE:          lot->count_available--;      break;
        case SLOT_RESERVED:           lot->count_reserved--;       break;
        case SLOT_OCCUPIED:           lot->count_occupied--;       break;
        case SLOT_EMERGENCY_RESERVED: lot->count_emergency--;      break;
        case SLOT_OUT_OF_SERVICE:     lot->count_out_of_service--; break;
        default: break;
    }
}

/* Helper: add 1 to the counter for the given state */
static void increment_counter(ParkingLot *lot, SlotState state) {
    switch (state) {
        case SLOT_AVAILABLE:          lot->count_available++;      break;
        case SLOT_RESERVED:           lot->count_reserved++;       break;
        case SLOT_OCCUPIED:           lot->count_occupied++;       break;
        case SLOT_EMERGENCY_RESERVED: lot->count_emergency++;      break;
        case SLOT_OUT_OF_SERVICE:     lot->count_out_of_service++; break;
        default: break;
    }
}

static ParkResult slot_transition_unlocked(ParkingLot *lot, int slot_id, SlotState new_state) {
    if (lot == NULL) {
        return PARK_ERR_INVALID_INPUT;
    }

    ParkingSlot *slot = get_slot(lot, slot_id);
    if (slot == NULL) {
        return PARK_ERR_INVALID_SLOT_ID;
    }

    SlotState old_state = slot->state;

    if (!is_valid_transition(old_state, new_state)) {
        return PARK_ERR_ILLEGAL_TRANSITION;
    }

    /* Update counters */
    decrement_counter(lot, old_state);
    slot->state = new_state;
    increment_counter(lot, new_state);

    /* Clear occupancy fields when becoming AVAILABLE */
    if (new_state == SLOT_AVAILABLE) {
        slot->occupied_plate[0] = '\0';
        slot->entry_time        = 0;
        slot->reserved_plate[0] = '\0';
        slot->reservation_expiry = 0;
    }

    return PARK_OK;
}

ParkResult slot_transition(ParkingLot *lot, int slot_id, SlotState new_state) {
    parking_lock();
    ParkResult result = slot_transition_unlocked(lot, slot_id, new_state);
    parking_unlock();
    return result;
}

/* ============================================================
 * NEAREST COMPATIBLE SLOT SEARCH
 * ============================================================
 * Algorithm:
 *   1. For each slot in the lot:
 *      a. Skip if not AVAILABLE
 *      b. Skip if not type-compatible
 *      c. Skip emergency-designated slots (unless is_emergency)
 *      d. Skip non-emergency slots (if is_emergency)
 *      e. Calculate Euclidean distance to zone entrance
 *      f. Track the slot with minimum distance
 *   2. Return the best slot's ID, or -1 if none found
 *
 * Time complexity: O(n) where n = total_slots.
 * This is fine for n <= 500.
 *
 * In simple terms: We look at every single parking space,
 * skip the ones that are taken or don't fit the vehicle,
 * and among the remaining ones, pick the closest to the
 * entrance. It's like walking through a parking lot and
 * remembering the best empty space you've seen.
 * ============================================================ */
int find_nearest_slot(const ParkingLot *lot, VehicleType vehicle_type,
                      ParkingZone preferred_zone, bool is_emergency) {
    if (lot == NULL) return -1;
    if (lot->total_slots == 0) return -1;

    /* Reference point: entrance of the preferred zone */
    int ref_x = ZONE_ENTRANCE_X[preferred_zone];
    int ref_y = ZONE_ENTRANCE_Y[preferred_zone];

    int    best_id   = -1;
    double best_dist = 1e18;  /* Start with a huge number */

    for (int i = 0; i < lot->total_slots; i++) {
        const ParkingSlot *slot = &lot->slots[i];

        /* 1. Must be AVAILABLE */
        if (slot->state != SLOT_AVAILABLE) {
            continue;
        }

        /* 2. Emergency logic:
         *    - Normal search: skip emergency-designated slots
         *    - Emergency search: ONLY consider emergency-designated slots
         */
        if (is_emergency && !slot->is_emergency) {
            continue;
        }
        if (!is_emergency && slot->is_emergency) {
            continue;
        }

        /* 3. Vehicle type compatibility */
        if (!is_emergency && !is_type_compatible(slot->vehicle_type, vehicle_type)) {
            continue;
        }

        /* 4. Calculate Euclidean distance to zone entrance */
        double dx = (double)(slot->pos_x - ref_x);
        double dy = (double)(slot->pos_y - ref_y);
        double dist = dx * dx + dy * dy;  /* Skip sqrt — comparing squares is equivalent */

        if (dist < best_dist) {
            best_dist = dist;
            best_id   = slot->id;
        }
    }

    return best_id;
}

/* ============================================================
 * VEHICLE CATEGORY & DISTANCE HELPERS
 * ============================================================ */
const char *vehicle_category_str(VehicleType type) {
    if (type == VEHICLE_MOTORCYCLE) return "2W";
    if (type == VEHICLE_EMERGENCY) return "EMERGENCY";
    return "4W";
}

int slot_distance_meters(const ParkingSlot *slot) {
    if (slot == NULL) return 0;
    int ref_x = ZONE_ENTRANCE_X[slot->zone];
    int ref_y = ZONE_ENTRANCE_Y[slot->zone];
    int dx = slot->pos_x - ref_x;
    int dy = slot->pos_y - ref_y;
    double dist = sqrt((double)(dx * dx + dy * dy));
    return (int)(dist * 5.0) + 5; /* 5m per grid unit + 5m base offset */
}

/* ============================================================
 * DIRECT PARK (ENTRY) & EXIT ACTIONS
 * ============================================================ */
ParkResult slot_park(ParkingLot *lot, const char *plate, VehicleType type,
                     ParkingZone zone, int *out_slot_id) {
    if (lot == NULL || plate == NULL || out_slot_id == NULL) return PARK_ERR_INVALID_INPUT;
    if (type < 0 || type >= VEHICLE_TYPE_COUNT || zone < 0 || zone >= ZONE_COUNT) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult vr = normalize_plate(plate, normalized, sizeof(normalized));
    if (vr != PARK_OK) return vr;

    parking_lock();
    for (int i = 0; i < lot->total_slots; i++) {
        if ((lot->slots[i].state == SLOT_OCCUPIED && strcmp(lot->slots[i].occupied_plate, normalized) == 0) ||
            (lot->slots[i].state == SLOT_RESERVED && strcmp(lot->slots[i].reserved_plate, normalized) == 0)) {
            parking_unlock(); return PARK_ERR_DUPLICATE_VEHICLE;
        }
    }
    bool is_emerg = (type == VEHICLE_EMERGENCY);
    int best_id = find_nearest_slot(lot, type, zone, is_emerg);
    if (best_id < 1) { parking_unlock(); return is_emerg ? PARK_ERR_EMERGENCY_FULL : PARK_ERR_PARKING_FULL; }
    ParkingSlot *slot = get_slot(lot, best_id);
    if (slot == NULL) { parking_unlock(); return PARK_ERR_INTERNAL; }
    ParkResult tr = slot_transition_unlocked(lot, best_id, SLOT_OCCUPIED);
    if (tr == PARK_OK) {
        safe_strcpy(slot->occupied_plate, sizeof(slot->occupied_plate), normalized);
        slot->entry_time = time(NULL);
        *out_slot_id = best_id;
    }
    parking_unlock();
    return tr;
}

static ParkResult slot_exit_by_id_unlocked(ParkingLot *lot, int slot_id) {
    ParkingSlot *slot = get_slot(lot, slot_id);
    if (slot == NULL) return PARK_ERR_INVALID_SLOT_ID;
    if (slot->state != SLOT_OCCUPIED) return PARK_ERR_VEHICLE_NOT_FOUND;
    return slot_transition_unlocked(lot, slot_id, SLOT_AVAILABLE);
}

ParkResult slot_exit_by_id(ParkingLot *lot, int slot_id) {
    if (lot == NULL) return PARK_ERR_INVALID_INPUT;
    parking_lock();
    ParkResult r = slot_exit_by_id_unlocked(lot, slot_id);
    parking_unlock();
    return r;
}

ParkResult slot_exit_by_plate(ParkingLot *lot, const char *plate, int *out_slot_id) {
    if (lot == NULL || plate == NULL) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult vr = normalize_plate(plate, normalized, sizeof(normalized));
    if (vr != PARK_OK) return vr;
    parking_lock();
    for (int i = 0; i < lot->total_slots; i++) {
        if (lot->slots[i].state == SLOT_OCCUPIED && strcmp(lot->slots[i].occupied_plate, normalized) == 0) {
            int sid = lot->slots[i].id;
            ParkResult r = slot_exit_by_id_unlocked(lot, sid);
            if (r == PARK_OK && out_slot_id != NULL) *out_slot_id = sid;
            parking_unlock(); return r;
        }
    }
    parking_unlock();
    return PARK_ERR_VEHICLE_NOT_FOUND;
}

ParkResult slot_reserve(ParkingLot *lot, const char *plate, VehicleType type,
                        ParkingZone zone, time_t expires_at, int *out_slot_id) {
    if (lot == NULL || plate == NULL || out_slot_id == NULL) return PARK_ERR_INVALID_INPUT;
    if (type < 0 || type >= VEHICLE_TYPE_COUNT || zone < 0 || zone >= ZONE_COUNT) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult vr = normalize_plate(plate, normalized, sizeof(normalized));
    if (vr != PARK_OK) return vr;
    parking_lock();
    for (int i = 0; i < lot->total_slots; i++) {
        if ((lot->slots[i].state == SLOT_OCCUPIED && strcmp(lot->slots[i].occupied_plate, normalized) == 0) ||
            (lot->slots[i].state == SLOT_RESERVED && strcmp(lot->slots[i].reserved_plate, normalized) == 0)) {
            parking_unlock(); return PARK_ERR_DUPLICATE_VEHICLE;
        }
    }
    bool is_emerg = (type == VEHICLE_EMERGENCY);
    int sid = find_nearest_slot(lot, type, zone, is_emerg);
    if (sid < 1) { parking_unlock(); return is_emerg ? PARK_ERR_EMERGENCY_FULL : PARK_ERR_PARKING_FULL; }
    ParkResult tr = slot_transition_unlocked(lot, sid, SLOT_RESERVED);
    if (tr == PARK_OK) {
        ParkingSlot *slot = get_slot(lot, sid);
        safe_strcpy(slot->reserved_plate, sizeof(slot->reserved_plate), normalized);
        slot->reservation_expiry = expires_at;
        *out_slot_id = sid;
    }
    parking_unlock();
    return tr;
}

ParkResult slot_check_in_reserved(ParkingLot *lot, const char *plate, int *out_slot_id) {
    if (lot == NULL || plate == NULL) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult vr = normalize_plate(plate, normalized, sizeof(normalized));
    if (vr != PARK_OK) return vr;
    time_t now = time(NULL);
    parking_lock();
    for (int i = 0; i < lot->total_slots; i++) {
        ParkingSlot *slot = &lot->slots[i];
        if (slot->state == SLOT_RESERVED && strcmp(slot->reserved_plate, normalized) == 0) {
            if (slot->reservation_expiry > 0 && now >= slot->reservation_expiry) {
                slot_transition_unlocked(lot, slot->id, SLOT_AVAILABLE);
                parking_unlock(); return PARK_ERR_RESERVATION_EXPIRED;
            }
            ParkResult tr = slot_transition_unlocked(lot, slot->id, SLOT_OCCUPIED);
            if (tr == PARK_OK) {
                safe_strcpy(slot->occupied_plate, sizeof(slot->occupied_plate), normalized);
                slot->reserved_plate[0] = '\0'; slot->reservation_expiry = 0; slot->entry_time = now;
                if (out_slot_id) *out_slot_id = slot->id;
            }
            parking_unlock(); return tr;
        }
    }
    parking_unlock(); return PARK_ERR_VEHICLE_NOT_FOUND;
}

ParkResult slot_cancel_reservation(ParkingLot *lot, const char *plate, int *out_slot_id) {
    if (lot == NULL || plate == NULL) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult vr = normalize_plate(plate, normalized, sizeof(normalized));
    if (vr != PARK_OK) return vr;
    parking_lock();
    for (int i = 0; i < lot->total_slots; i++) {
        if (lot->slots[i].state == SLOT_RESERVED && strcmp(lot->slots[i].reserved_plate, normalized) == 0) {
            int sid = lot->slots[i].id;
            ParkResult tr = slot_transition_unlocked(lot, sid, SLOT_AVAILABLE);
            if (tr == PARK_OK && out_slot_id) *out_slot_id = sid;
            parking_unlock(); return tr;
        }
    }
    parking_unlock(); return PARK_ERR_VEHICLE_NOT_FOUND;
}

int release_expired_reservations(ParkingLot *lot, time_t now) {
    if (lot == NULL) return 0;
    parking_lock();
    int released = 0;
    for (int i = 0; i < lot->total_slots; i++) {
        ParkingSlot *slot = &lot->slots[i];
        if (slot->state == SLOT_RESERVED && slot->reservation_expiry > 0 && now >= slot->reservation_expiry) {
            if (slot_transition_unlocked(lot, slot->id, SLOT_AVAILABLE) == PARK_OK) released++;
        }
    }
    parking_unlock();
    return released;
}

