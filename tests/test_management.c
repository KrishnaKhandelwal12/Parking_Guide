#include <stdio.h>
#include "parking.h"
int main(void) {
  ParkingLot lot;
  if (parking_lot_init(&lot, 10) != PARK_OK) return 1;
  int before = lot.count_available;
  if (slot_transition(&lot, 1, SLOT_OUT_OF_SERVICE) != PARK_OK) return 2;
  if (lot.count_out_of_service != 1 || lot.count_available != before - 1) return 3;
  if (find_nearest_slot(&lot, VEHICLE_CAR, ZONE_A, false) == 1) return 4;
  if (slot_transition(&lot, 1, SLOT_AVAILABLE) != PARK_OK) return 5;
  if (lot.count_out_of_service != 0 || lot.count_available != before) return 6;
  puts("Management tests passed: disable, allocation exclusion, enable, counters");
  return 0;
}
