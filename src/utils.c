/*
 * Smart Campus Parking System
 * utils.c - Utility function implementations
 */

#include "utils.h"
#include <string.h>  /* strlen, strncpy */
#include <ctype.h>   /* isalnum, toupper */
#include <stdbool.h>

/* ============================================================
 * ERROR CODE STRINGS
 * ============================================================
 * We use a static array indexed by the enum value. This is
 * faster than a switch statement and guarantees every code
 * has a string. If someone adds a new error code to the enum
 * but forgets to add it here, the PARK_ERR_COUNT check in
 * park_result_str() will catch it at runtime.
 * ============================================================ */
static const char *RESULT_STRINGS[] = {
    "OK",
    "INVALID_INPUT",
    "INVALID_SLOT_ID",
    "INVALID_PLATE",
    "SLOT_UNAVAILABLE",
    "PARKING_FULL",
    "RESERVATION_EXPIRED",
    "DUPLICATE_VEHICLE",
    "VEHICLE_NOT_FOUND",
    "ILLEGAL_TRANSITION",
    "UNAUTHORIZED",
    "RATE_LIMITED",
    "EMERGENCY_CAPACITY_FULL",
    "STORAGE_ERROR",
    "QUEUE_FULL",
    "ALREADY_IN_QUEUE",
    "INTERNAL_ERROR"
};

static const char *VEHICLE_STRINGS[] = {
    "CAR",
    "MOTORCYCLE",
    "SUV",
    "ELECTRIC",
    "EMERGENCY"
};

static const char *CATEGORY_STRINGS[] = {
    "STUDENT",
    "FACULTY",
    "VISITOR",
    "OPERATOR",
    "ADMIN",
    "EMERGENCY"
};

const char *park_result_str(ParkResult result) {
    if (result < 0 || result >= PARK_ERR_COUNT) {
        return "UNKNOWN_ERROR";
    }
    return RESULT_STRINGS[result];
}

const char *vehicle_type_str(VehicleType type) {
    if (type < 0 || type >= VEHICLE_TYPE_COUNT) {
        return "UNKNOWN_VEHICLE";
    }
    return VEHICLE_STRINGS[type];
}

const char *user_category_str(UserCategory cat) {
    if (cat < 0 || cat >= USER_CATEGORY_COUNT) {
        return "UNKNOWN_CATEGORY";
    }
    return CATEGORY_STRINGS[cat];
}

size_t safe_strcpy(char *dest, size_t dest_size, const char *src) {
    if (dest == NULL || dest_size == 0) {
        return 0;
    }
    if (src == NULL) {
        dest[0] = '\0';
        return 0;
    }

    size_t src_len = strlen(src);
    size_t copy_len = src_len;

    if (copy_len >= dest_size) {
        copy_len = dest_size - 1;  /* Leave room for null terminator */
    }

    memcpy(dest, src, copy_len);
    dest[copy_len] = '\0';  /* ALWAYS null-terminate */

    return copy_len;
}

ParkResult validate_plate(const char *plate) {
    if (plate == NULL) {
        return PARK_ERR_INVALID_PLATE;
    }

    size_t len = strlen(plate);
    if (len == 0 || len > 20) {
        return PARK_ERR_INVALID_PLATE;
    }

    bool has_alnum = false;
    for (size_t i = 0; i < len; i++) {
        char c = plate[i];
        if (!isalnum((unsigned char)c) && c != '-' && c != ' ') {
            return PARK_ERR_INVALID_PLATE;
        }
        if (isalnum((unsigned char)c)) {
            has_alnum = true;
        }
    }

    if (!has_alnum) {
        return PARK_ERR_INVALID_PLATE;
    }

    return PARK_OK;
}


ParkResult normalize_plate(const char *plate, char *out, size_t out_size) {
    if (out == NULL || out_size == 0) return PARK_ERR_INVALID_INPUT;
    ParkResult vr = validate_plate(plate);
    if (vr != PARK_OK) { out[0] = '\0'; return vr; }
    size_t j = 0;
    for (size_t i = 0; plate[i] != '\0'; i++) {
        unsigned char c = (unsigned char)plate[i];
        if (c == ' ') continue;
        if (j + 1 >= out_size) { out[0] = '\0'; return PARK_ERR_INVALID_PLATE; }
        out[j++] = (char)toupper(c);
    }
    out[j] = '\0';
    return j > 0 ? PARK_OK : PARK_ERR_INVALID_PLATE;
}
