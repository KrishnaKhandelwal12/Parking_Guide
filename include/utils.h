/*
 * Smart Campus Parking System
 * utils.h - Common types, error codes, and utility function declarations
 *
 * This header defines the error codes used throughout the system and
 * declares helper functions for safe string handling and time utilities.
 */

#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>  /* size_t */
#include <time.h>    /* time_t */

/* ============================================================
 * ERROR CODES
 * ============================================================
 * Every operation in the system returns one of these codes.
 * This avoids magic numbers and makes error handling explicit.
 *
 * In simple terms: Instead of returning -1 or 0 or 42 and
 * hoping the caller remembers what each number means, we give
 * each error a descriptive name. The compiler treats them as
 * integers internally, but our code reads like English.
 * ============================================================ */
typedef enum {
    PARK_OK = 0,                   /* Operation succeeded */
    PARK_ERR_INVALID_INPUT,        /* NULL pointer, empty string, bad parameter */
    PARK_ERR_INVALID_SLOT_ID,      /* Slot ID out of valid range */
    PARK_ERR_INVALID_PLATE,        /* License plate failed validation */
    PARK_ERR_SLOT_UNAVAILABLE,     /* Slot is not in AVAILABLE state */
    PARK_ERR_PARKING_FULL,         /* No compatible slot found */
    PARK_ERR_RESERVATION_EXPIRED,  /* Reservation has expired */
    PARK_ERR_DUPLICATE_VEHICLE,    /* Vehicle already parked/booked */
    PARK_ERR_VEHICLE_NOT_FOUND,    /* Vehicle not in the system */
    PARK_ERR_ILLEGAL_TRANSITION,   /* State machine rejected the transition */
    PARK_ERR_UNAUTHORIZED,         /* User lacks permission */
    PARK_ERR_RATE_LIMITED,         /* Too many requests */
    PARK_ERR_EMERGENCY_FULL,       /* Emergency capacity exhausted */
    PARK_ERR_STORAGE_ERROR,        /* Database/file operation failed */
    PARK_ERR_QUEUE_FULL,           /* Waiting queue at capacity */
    PARK_ERR_ALREADY_IN_QUEUE,     /* Vehicle already in waiting queue */
    PARK_ERR_INTERNAL,             /* Unexpected internal error */
    PARK_ERR_COUNT                 /* Sentinel: total number of error codes */
} ParkResult;

/* ============================================================
 * VEHICLE TYPES
 * ============================================================
 * Each slot is compatible with one or more vehicle types.
 * Each vehicle has exactly one type.
 * ============================================================ */
typedef enum {
    VEHICLE_CAR = 0,
    VEHICLE_MOTORCYCLE,
    VEHICLE_SUV,
    VEHICLE_ELECTRIC,
    VEHICLE_EMERGENCY,          /* Ambulance, fire truck, police */
    VEHICLE_TYPE_COUNT          /* Sentinel */
} VehicleType;

/* ============================================================
 * USER CATEGORIES
 * ============================================================ */
typedef enum {
    USER_STUDENT = 0,
    USER_FACULTY,
    USER_VISITOR,
    USER_OPERATOR,
    USER_ADMIN,
    USER_EMERGENCY,
    USER_CATEGORY_COUNT
} UserCategory;

/* --- String conversion helpers --- */

/*
 * Returns a human-readable string for a ParkResult code.
 * Example: park_result_str(PARK_ERR_PARKING_FULL) -> "PARKING_FULL"
 * Never returns NULL.
 */
const char *park_result_str(ParkResult result);

/*
 * Returns a human-readable string for a VehicleType.
 * Example: vehicle_type_str(VEHICLE_CAR) -> "CAR"
 */
const char *vehicle_type_str(VehicleType type);

/*
 * Returns a human-readable string for a UserCategory.
 */
const char *user_category_str(UserCategory cat);

/* --- Safe string helpers --- */

/*
 * Safe string copy with guaranteed null termination.
 * Copies at most (dest_size - 1) characters from src to dest,
 * always null-terminates dest.
 *
 * In simple terms: strncpy() might not add a '\0' at the end
 * if src is too long, leaving a "runaway" string that causes
 * crashes. This function ALWAYS adds the '\0'.
 *
 * Returns: number of characters copied (excluding '\0'),
 *          or 0 if dest is NULL or dest_size is 0.
 */
size_t safe_strcpy(char *dest, size_t dest_size, const char *src);

/*
 * Validate a license plate string.
 * Rules: 1-20 characters, alphanumeric and hyphens only, not empty.
 * Returns: PARK_OK if valid, PARK_ERR_INVALID_PLATE otherwise.
 */
ParkResult validate_plate(const char *plate);

/* Normalize a valid plate: remove spaces and convert letters to uppercase. */
ParkResult normalize_plate(const char *plate, char *out, size_t out_size);

#endif /* UTILS_H */
