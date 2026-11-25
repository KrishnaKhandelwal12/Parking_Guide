#ifndef QUEUE_H
#define QUEUE_H

#include "parking.h"
#include <stdbool.h>
#include <time.h>

#define MAX_QUEUE_ENTRIES 100
#define QUEUE_STATE_FILE "data/waiting_queue.dat"

typedef struct {
    char plate[MAX_PLATE_LEN];
    VehicleType vehicle_type;
    ParkingZone preferred_zone;
    time_t joined_at;
} QueueEntry;

typedef struct {
    QueueEntry entries[MAX_QUEUE_ENTRIES];
    int count;
} WaitingQueue;

void queue_init(WaitingQueue *queue);
ParkResult queue_join(WaitingQueue *queue, const ParkingLot *lot, const char *plate,
                      VehicleType type, ParkingZone zone, int *out_position);
ParkResult queue_leave(WaitingQueue *queue, const char *plate);
int queue_position(const WaitingQueue *queue, const char *plate);
const QueueEntry *queue_entry_at(const WaitingQueue *queue, int index);
int queue_process(WaitingQueue *queue, ParkingLot *lot, time_t now, int reservation_seconds);
bool queue_save(const WaitingQueue *queue, const char *path);
bool queue_load(WaitingQueue *queue, const char *path);

#endif
