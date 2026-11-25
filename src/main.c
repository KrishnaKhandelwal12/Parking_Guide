/*
 * Smart Campus Parking System
 * main.c - Main entry point
 */

#include "parking.h"
#include "server.h"
#include "utils.h"
#include "persistence.h"
#include "queue.h"
#include <stdio.h>
#include <stdlib.h>

#define DEFAULT_PORT "8080"
#define DEFAULT_SLOTS 40
#define DEFAULT_WEB_DIR "web"

int main(int argc, char *argv[]) {
    const char *port = DEFAULT_PORT;
    const char *web_dir = DEFAULT_WEB_DIR;
    int num_slots = DEFAULT_SLOTS;

    if (argc >= 2) {
        port = argv[1];
    }
    if (argc >= 3) {
        num_slots = atoi(argv[2]);
        if (num_slots <= 0 || num_slots > MAX_SLOTS) {
            num_slots = DEFAULT_SLOTS;
        }
    }
    if (argc >= 4) {
        web_dir = argv[3];
    }

    printf("====================================================\n");
    printf("   Smart Campus Parking System - C Web Backend      \n");
    printf("====================================================\n");

    /* 1. Initialize core parking lot in C */
    static ParkingLot lot;
    ParkResult r = parking_lot_init(&lot, num_slots);
    if (r != PARK_OK) {
        fprintf(stderr, "[ERROR] Failed to initialize parking lot: %s\n", park_result_str(r));
        return 1;
    }

    if (persistence_load(&lot, PARKING_STATE_FILE)) {
        int expired = release_expired_reservations(&lot, time(NULL));
        if (expired > 0) persistence_save(&lot, PARKING_STATE_FILE);
        printf("[INFO] Restored parking state from %s.\n", PARKING_STATE_FILE);
    } else {
        persistence_save(&lot, PARKING_STATE_FILE);
        printf("[INFO] No compatible saved state found; started a fresh parking lot.\n");
    }

    printf("[INFO] Initialized %d parking slots across 4 zones.\n", lot.total_slots);
    printf("[INFO] Available: %d | Emergency: %d\n", lot.count_available, lot.count_emergency);

    /* 2. Restore waiting queue */
    static WaitingQueue queue;
    queue_init(&queue);
    if (queue_load(&queue, QUEUE_STATE_FILE)) {
        printf("[INFO] Restored %d waiting queue entries.\n", queue.count);
    } else {
        queue_save(&queue, QUEUE_STATE_FILE);
    }

    /* If capacity is already available after restart, promote compatible queued vehicles. */
    if (queue_process(&queue, &lot, time(NULL), 600) > 0) {
        persistence_save(&lot, PARKING_STATE_FILE);
        queue_save(&queue, QUEUE_STATE_FILE);
    }

    /* 3. Start HTTP server */
    return server_run(port, web_dir, &lot, &queue);
}
