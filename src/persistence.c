#include "persistence.h"
#include <stdio.h>
#include <string.h>

#define STATE_MAGIC "PARKING_STATE_V1"

bool persistence_save(const ParkingLot *lot, const char *path) {
    if (lot == NULL || path == NULL || path[0] == '\0') return false;

    char tmp_path[512];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    if (n <= 0 || (size_t)n >= sizeof(tmp_path)) return false;

    FILE *fp = fopen(tmp_path, "w");
    if (fp == NULL) return false;

    if (fprintf(fp, "%s %d\n", STATE_MAGIC, lot->total_slots) < 0) {
        fclose(fp); remove(tmp_path); return false;
    }

    for (int i = 0; i < lot->total_slots; i++) {
        const ParkingSlot *s = &lot->slots[i];
        if (fprintf(fp, "%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%lld\t%s\t%lld\n",
                    s->id, (int)s->state, (int)s->vehicle_type, (int)s->zone,
                    s->is_emergency ? 1 : 0, s->pos_x, s->pos_y,
                    s->reserved_plate[0] ? s->reserved_plate : "-",
                    (long long)s->reservation_expiry,
                    s->occupied_plate[0] ? s->occupied_plate : "-",
                    (long long)s->entry_time) < 0) {
            fclose(fp); remove(tmp_path); return false;
        }
    }

    if (fclose(fp) != 0) { remove(tmp_path); return false; }
    remove(path);
    if (rename(tmp_path, path) != 0) { remove(tmp_path); return false; }
    return true;
}

bool persistence_load(ParkingLot *lot, const char *path) {
    if (lot == NULL || path == NULL || path[0] == '\0') return false;

    FILE *fp = fopen(path, "r");
    if (fp == NULL) return false;

    char magic[64] = {0};
    int total = 0;
    if (fscanf(fp, "%63s %d\n", magic, &total) != 2 ||
        strcmp(magic, STATE_MAGIC) != 0 || total != lot->total_slots ||
        total < 1 || total > MAX_SLOTS) {
        fclose(fp); return false;
    }

    ParkingLot loaded = *lot;
    for (int i = 0; i < total; i++) {
        int id, state, type, zone, emergency, x, y;
        long long expiry, entry;
        char reserved[MAX_PLATE_LEN] = {0};
        char occupied[MAX_PLATE_LEN] = {0};
        int fields = fscanf(fp, "%d\t%d\t%d\t%d\t%d\t%d\t%d\t%20s\t%lld\t%20s\t%lld\n",
                            &id, &state, &type, &zone, &emergency, &x, &y,
                            reserved, &expiry, occupied, &entry);
        if (fields != 11 || id != i + 1 || state < 0 || state >= SLOT_STATE_COUNT ||
            type < 0 || type >= VEHICLE_TYPE_COUNT || zone < 0 || zone >= ZONE_COUNT) {
            fclose(fp); return false;
        }

        ParkingSlot *s = &loaded.slots[i];
        s->id = id;
        s->state = (SlotState)state;
        s->vehicle_type = (VehicleType)type;
        s->zone = (ParkingZone)zone;
        s->is_emergency = emergency != 0;
        s->pos_x = x; s->pos_y = y;
        safe_strcpy(s->reserved_plate, sizeof(s->reserved_plate), strcmp(reserved, "-") == 0 ? "" : reserved);
        s->reservation_expiry = (time_t)expiry;
        safe_strcpy(s->occupied_plate, sizeof(s->occupied_plate), strcmp(occupied, "-") == 0 ? "" : occupied);
        s->entry_time = (time_t)entry;
    }

    fclose(fp);
    *lot = loaded;
    parking_lot_recount(lot);
    return true;
}
