#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include "parking.h"

#define PARKING_STATE_FILE "data/parking_state.dat"

/* Returns true when state was loaded/saved successfully. */
bool persistence_save(const ParkingLot *lot, const char *path);
bool persistence_load(ParkingLot *lot, const char *path);

#endif
