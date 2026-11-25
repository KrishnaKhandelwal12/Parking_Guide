/*
 * Smart Campus Parking System
 * parking.h - Core parking data model and allocation engine
 *
 * This module defines:
 *   - Slot states (the state machine)
 *   - Parking slot structure
 *   - Parking lot structure
 *   - Slot allocation (nearest compatible slot search)
 *   - State transition validation
 *
 * In simple terms: This is the "brain" of the parking system.
 * It knows what each parking space looks like, what state it's in,
 * and how to find the best available space for a vehicle.
 */

#ifndef PARKING_H
#define PARKING_H

#include "utils.h"
#include <time.h>
#include <stdbool.h>

/* ============================================================
 * PARKING SLOT STATES
 * ============================================================
 * A parking slot is always in exactly one of these states.
 * The C backend enforces which transitions are legal.
 *
 * In simple terms: Think of a traffic light — it can be red,
 * yellow, or green, and it changes in a specific order. A
 * parking slot works the same way: it goes through defined
 * states, and the backend controls every legal change.
 *
 * Legal transitions:
 *   AVAILABLE         -> RESERVED           (user reserves a slot)
 *   AVAILABLE         -> OCCUPIED           (walk-in/direct campus entry)
 *   RESERVED          -> OCCUPIED           (reserved vehicle enters)
 *   RESERVED          -> AVAILABLE          (reservation cancelled/expires)
 *   OCCUPIED          -> AVAILABLE          (vehicle exits)
 *   AVAILABLE         -> EMERGENCY_RESERVED (authorized emergency)
 *   EMERGENCY_RESERVED-> AVAILABLE          (emergency released)
 *   AVAILABLE         -> OUT_OF_SERVICE     (admin action)
 *   OUT_OF_SERVICE    -> AVAILABLE          (admin action)
 * ============================================================ */
typedef enum {
    SLOT_AVAILABLE = 0,
    SLOT_RESERVED,
    SLOT_OCCUPIED,
    SLOT_EMERGENCY_RESERVED,
    SLOT_OUT_OF_SERVICE,
    SLOT_STATE_COUNT           /* Sentinel: total number of states */
} SlotState;

/*
 * Returns a human-readable string for a slot state.
 * Example: slot_state_str(SLOT_AVAILABLE) -> "AVAILABLE"
 */
const char *slot_state_str(SlotState state);

/* ============================================================
 * PARKING ZONE
 * ============================================================
 * Zones represent physical areas of the parking lot.
 * Each zone has a name and a reference position for
 * distance calculation (e.g., the zone entrance).
 * ============================================================ */
#define MAX_ZONE_NAME 32

typedef enum {
    ZONE_A = 0,
    ZONE_B,
    ZONE_C,
    ZONE_D,
    ZONE_COUNT
} ParkingZone;

const char *zone_str(ParkingZone zone);

/* ============================================================
 * PARKING SLOT
 * ============================================================
 * Represents a single physical parking space.
 *
 * Fields:
 *   id              - Unique slot identifier (1-based)
 *   state           - Current state (AVAILABLE, OCCUPIED, etc.)
 *   vehicle_type    - What type of vehicle this slot fits
 *   zone            - Which zone this slot belongs to
 *   is_emergency    - If true, reserved for emergency vehicles only
 *   pos_x, pos_y    - Grid position for distance calculation
 *   reserved_plate  - Plate number associated with an active reservation
 *   reservation_expiry - Unix timestamp when reservation expires (0 = no timeout)
 *   occupied_plate  - Plate number of vehicle currently in slot
 *   entry_time      - When the vehicle entered
 * ============================================================ */
#define MAX_PLATE_LEN 21     /* 20 chars + null terminator */

typedef struct {
    int             id;
    SlotState       state;
    VehicleType     vehicle_type;
    ParkingZone     zone;
    bool            is_emergency;    /* Dedicated emergency slot? */
    int             pos_x;           /* Grid column (for distance calc) */
    int             pos_y;           /* Grid row (for distance calc) */

    /* Reservation fields */
    char            reserved_plate[MAX_PLATE_LEN];
    time_t          reservation_expiry; /* 0 = no active reservation */

    /* Occupancy fields */
    char            occupied_plate[MAX_PLATE_LEN];
    time_t          entry_time;      /* 0 = not occupied */
} ParkingSlot;

/* ============================================================
 * PARKING LOT
 * ============================================================
 * The top-level container for all parking slots.
 *
 * In simple terms: This is the entire parking lot stored in
 * memory. It holds an array of slots and counters that tell
 * us at a glance how many slots are free, occupied, etc.
 * ============================================================ */
#define MAX_SLOTS 500   /* Maximum capacity for hackathon demo */

typedef struct {
    ParkingSlot     slots[MAX_SLOTS];
    int             total_slots;
    int             count_available;
    int             count_occupied;
    int             count_reserved;
    int             count_emergency;
    int             count_out_of_service;
} ParkingLot;

/* ============================================================
 * FUNCTION DECLARATIONS
 * ============================================================ */

/*
 * Initialize a parking lot with the given number of slots.
 * Sets up zones, vehicle types, positions, and emergency slots.
 *
 * Parameters:
 *   lot          - Pointer to the ParkingLot to initialize
 *   total_slots  - Number of slots to create (1 to MAX_SLOTS)
 *
 * Returns: PARK_OK on success, error code on failure
 *
 * The lot is laid out as follows for the demo:
 *   - Slots divided equally among 4 zones (A, B, C, D)
 *   - Vehicle types distributed: ~40% CAR, ~20% SUV, ~20% MOTORCYCLE, ~15% ELECTRIC, ~5% EMERGENCY
 *   - Positions arranged in a grid within each zone
 *   - Last 2 slots in each zone are emergency-designated
 *   - All slots start as AVAILABLE
 */
ParkResult parking_lot_init(ParkingLot *lot, int total_slots);

/*
 * Validate whether a state transition is legal.
 *
 * Parameters:
 *   from - Current state of the slot
 *   to   - Desired new state
 *
 * Returns: true if the transition is allowed, false otherwise
 */
bool is_valid_transition(SlotState from, SlotState to);

/*
 * Attempt to transition a slot to a new state.
 * Checks validity, updates the slot, and adjusts lot counters.
 *
 * Parameters:
 *   lot     - The parking lot
 *   slot_id - ID of the slot to transition (1-based)
 *   new_state - Desired new state
 *
 * Returns: PARK_OK on success, PARK_ERR_ILLEGAL_TRANSITION if
 *          the transition is not valid, PARK_ERR_INVALID_SLOT_ID
 *          if the slot ID is out of range.
 */
ParkResult slot_transition(ParkingLot *lot, int slot_id, SlotState new_state);

/*
 * Find the nearest compatible AVAILABLE slot for a vehicle.
 *
 * "Nearest" means smallest Euclidean distance from the zone
 * entrance point to the slot's position.
 *
 * This function performs an O(n) scan of all slots, which is
 * perfectly fine for our scale (up to 500 slots).
 *
 * Parameters:
 *   lot           - The parking lot (read-only for search)
 *   vehicle_type  - Type of vehicle looking for a slot
 *   preferred_zone - Zone to search near (uses zone entrance as reference)
 *   is_emergency  - If true, search ONLY emergency-designated slots
 *
 * Returns: Slot ID (1-based) of the best slot, or -1 if none found
 */
int find_nearest_slot(const ParkingLot *lot, VehicleType vehicle_type,
                      ParkingZone preferred_zone, bool is_emergency);

/*
 * Get a pointer to a slot by ID (1-based).
 * Returns NULL if ID is invalid.
 */
ParkingSlot *get_slot(ParkingLot *lot, int slot_id);
const ParkingSlot *get_slot_const(const ParkingLot *lot, int slot_id);

/*
 * Recalculate all counters by scanning slots.
 * Use after bulk operations or on startup to ensure consistency.
 */
void parking_lot_recount(ParkingLot *lot);

/*
 * Check if a vehicle type is compatible with a slot's designated type.
 * Example: A MOTORCYCLE can park in a MOTORCYCLE slot but not an SUV slot.
 * EMERGENCY vehicles can park in any slot during emergencies.
 */
bool is_type_compatible(VehicleType slot_type, VehicleType vehicle_type);

/*
 * Returns vehicle category string: "2W", "4W", or "EMERGENCY".
 */
const char *vehicle_category_str(VehicleType type);

/*
 * Calculates physical walking/driving distance from slot to zone entrance in meters.
 */
int slot_distance_meters(const ParkingSlot *slot);

/*
 * Park a vehicle directly (e.g. at campus gate / entry point).
 * Validates plate, checks for duplicates, searches nearest compatible AVAILABLE slot,
 * sets slot to OCCUPIED, records plate and timestamp.
 *
 * Parameters:
 *   lot          - Parking lot pointer
 *   plate        - Vehicle license plate string
 *   type         - Vehicle type
 *   zone         - Preferred zone entrance
 *   out_slot_id  - Output allocated slot ID (1-based)
 *
 * Returns: PARK_OK on success, or appropriate error code.
 */
ParkResult slot_park(ParkingLot *lot, const char *plate, VehicleType type,
                     ParkingZone zone, int *out_slot_id);

/* Reserve the nearest compatible slot for a vehicle. */
ParkResult slot_reserve(ParkingLot *lot, const char *plate, VehicleType type,
                        ParkingZone zone, time_t expires_at, int *out_slot_id);

/* Convert a RESERVED slot to OCCUPIED when the reserved vehicle arrives. */
ParkResult slot_check_in_reserved(ParkingLot *lot, const char *plate, int *out_slot_id);

/* Cancel an active reservation by plate and release its slot. */
ParkResult slot_cancel_reservation(ParkingLot *lot, const char *plate, int *out_slot_id);

/* Release any reservations whose expiry time has passed. Returns count released. */
int release_expired_reservations(ParkingLot *lot, time_t now);

/*
 * Release an occupied slot by slot ID (1-based).
 * Sets state back to AVAILABLE, clears plate and entry time.
 */
ParkResult slot_exit_by_id(ParkingLot *lot, int slot_id);

/*
 * Release an occupied slot by license plate.
 * Searches for slot with matching plate, sets state back to AVAILABLE,
 * and outputs the freed slot ID.
 */
ParkResult slot_exit_by_plate(ParkingLot *lot, const char *plate, int *out_slot_id);

#endif /* PARKING_H */
