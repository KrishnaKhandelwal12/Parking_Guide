#include <stdio.h>
#include <pthread.h>
#include <time.h>
#include "parking.h"

#define THREAD_COUNT 100

typedef struct {
    ParkingLot *lot;
    int index;
    ParkResult result;
    int slot_id;
} Worker;

static pthread_barrier_t start_barrier;

static void *reserve_worker(void *arg) {
    Worker *w = (Worker *)arg;
    char plate[MAX_PLATE_LEN];
    snprintf(plate, sizeof(plate), "RACE%03d", w->index);
    pthread_barrier_wait(&start_barrier);
    w->result = slot_reserve(w->lot, plate, VEHICLE_CAR, ZONE_A, time(NULL) + 600, &w->slot_id);
    return NULL;
}

int main(void) {
    ParkingLot lot;
    if (parking_lot_init(&lot, 40) != PARK_OK) return 2;

    /* Leave exactly one normal CAR-compatible slot available. */
    int remaining = -1;
    for (int i = 0; i < lot.total_slots; i++) {
        ParkingSlot *s = &lot.slots[i];
        if (!s->is_emergency && is_type_compatible(s->vehicle_type, VEHICLE_CAR) && remaining < 0) {
            remaining = s->id;
        } else {
            s->state = SLOT_OUT_OF_SERVICE;
        }
    }
    if (remaining < 0) return 3;
    lot.slots[remaining - 1].state = SLOT_AVAILABLE;
    parking_lot_recount(&lot);

    pthread_t threads[THREAD_COUNT];
    Worker workers[THREAD_COUNT];
    pthread_barrier_init(&start_barrier, NULL, THREAD_COUNT);

    for (int i = 0; i < THREAD_COUNT; i++) {
        workers[i] = (Worker){ .lot = &lot, .index = i, .result = PARK_ERR_INTERNAL, .slot_id = -1 };
        if (pthread_create(&threads[i], NULL, reserve_worker, &workers[i]) != 0) return 4;
    }
    for (int i = 0; i < THREAD_COUNT; i++) pthread_join(threads[i], NULL);
    pthread_barrier_destroy(&start_barrier);

    int success = 0, full = 0, other = 0;
    for (int i = 0; i < THREAD_COUNT; i++) {
        if (workers[i].result == PARK_OK) success++;
        else if (workers[i].result == PARK_ERR_PARKING_FULL) full++;
        else other++;
    }

    printf("Concurrent reservation stress test: %d callers, 1 slot\n", THREAD_COUNT);
    printf("success=%d full=%d other=%d reserved_count=%d available_count=%d\n",
           success, full, other, lot.count_reserved, lot.count_available);

    if (success != 1 || full != THREAD_COUNT - 1 || other != 0 ||
        lot.count_reserved != 1 || lot.count_available != 0 ||
        lot.slots[remaining - 1].state != SLOT_RESERVED) {
        printf("FAIL: final slot was not claimed exactly once.\n");
        return 1;
    }
    printf("PASS: exactly one caller claimed the final slot.\n");
    return 0;
}
