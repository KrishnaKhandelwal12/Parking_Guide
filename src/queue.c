#include "queue.h"
#include "utils.h"
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>

#define QUEUE_MAGIC "PARKING_QUEUE_V1"
static atomic_flag g_queue_lock = ATOMIC_FLAG_INIT;
static void qlock(void) { while (atomic_flag_test_and_set_explicit(&g_queue_lock, memory_order_acquire)) { } }
static void qunlock(void) { atomic_flag_clear_explicit(&g_queue_lock, memory_order_release); }

void queue_init(WaitingQueue *queue) { if (queue) memset(queue, 0, sizeof(*queue)); }

static int find_plate_unlocked(const WaitingQueue *queue, const char *normalized) {
    for (int i=0; i<queue->count; i++) if (strcmp(queue->entries[i].plate, normalized)==0) return i;
    return -1;
}

static bool vehicle_active(const ParkingLot *lot, const char *normalized) {
    if (!lot) return false;
    for (int i=0; i<lot->total_slots; i++) {
        const ParkingSlot *s=&lot->slots[i];
        if ((s->state==SLOT_RESERVED && strcmp(s->reserved_plate, normalized)==0) ||
            (s->state==SLOT_OCCUPIED && strcmp(s->occupied_plate, normalized)==0)) return true;
    }
    return false;
}

ParkResult queue_join(WaitingQueue *queue, const ParkingLot *lot, const char *plate,
                      VehicleType type, ParkingZone zone, int *out_position) {
    if (!queue || !lot || !plate) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN];
    ParkResult nr=normalize_plate(plate, normalized, sizeof(normalized));
    if (nr!=PARK_OK) return nr;
    qlock();
    if (find_plate_unlocked(queue, normalized)>=0) { qunlock(); return PARK_ERR_ALREADY_IN_QUEUE; }
    if (vehicle_active(lot, normalized)) { qunlock(); return PARK_ERR_DUPLICATE_VEHICLE; }
    if (find_nearest_slot(lot, type, zone, false)>=1) { qunlock(); return PARK_ERR_SLOT_UNAVAILABLE; }
    if (queue->count>=MAX_QUEUE_ENTRIES) { qunlock(); return PARK_ERR_QUEUE_FULL; }
    QueueEntry *e=&queue->entries[queue->count++];
    safe_strcpy(e->plate,sizeof(e->plate),normalized); e->vehicle_type=type; e->preferred_zone=zone; e->joined_at=time(NULL);
    if (out_position) *out_position=queue->count;
    qunlock(); return PARK_OK;
}

ParkResult queue_leave(WaitingQueue *queue, const char *plate) {
    if (!queue || !plate) return PARK_ERR_INVALID_INPUT;
    char normalized[MAX_PLATE_LEN]; if (normalize_plate(plate,normalized,sizeof(normalized))!=PARK_OK) return PARK_ERR_INVALID_PLATE;
    qlock(); int idx=find_plate_unlocked(queue,normalized);
    if (idx<0) { qunlock(); return PARK_ERR_VEHICLE_NOT_FOUND; }
    for (int i=idx;i<queue->count-1;i++) queue->entries[i]=queue->entries[i+1];
    queue->count--; memset(&queue->entries[queue->count],0,sizeof(QueueEntry));
    qunlock(); return PARK_OK;
}

int queue_position(const WaitingQueue *queue, const char *plate) {
    if (!queue || !plate) return -1;
    char normalized[MAX_PLATE_LEN];
    if (normalize_plate(plate,normalized,sizeof(normalized))!=PARK_OK) return -1;
    qlock(); int idx=find_plate_unlocked(queue,normalized); qunlock(); return idx<0?-1:idx+1;
}

const QueueEntry *queue_entry_at(const WaitingQueue *queue, int index) {
    if (!queue || index<0 || index>=queue->count) return NULL;
    return &queue->entries[index];
}

int queue_process(WaitingQueue *queue, ParkingLot *lot, time_t now, int reservation_seconds) {
    if (!queue || !lot) return 0;
    int promoted=0;
    qlock();
    for (int i=0; i<queue->count; ) {
        QueueEntry e=queue->entries[i]; int sid=-1;
        ParkResult r=slot_reserve(lot,e.plate,e.vehicle_type,e.preferred_zone,now+reservation_seconds,&sid);
        if (r==PARK_OK || r==PARK_ERR_DUPLICATE_VEHICLE) {
            for (int j=i;j<queue->count-1;j++) queue->entries[j]=queue->entries[j+1];
            queue->count--; memset(&queue->entries[queue->count],0,sizeof(QueueEntry));
            if (r==PARK_OK) promoted++;
            continue;
        }
        i++;
    }
    qunlock(); return promoted;
}

bool queue_save(const WaitingQueue *queue, const char *path) {
    if (!queue || !path) return false;
    FILE *fp=fopen(path,"w");
    if(!fp) return false;
    fprintf(fp,"%s %d\n",QUEUE_MAGIC,queue->count);
    for(int i=0;i<queue->count;i++){const QueueEntry *e=&queue->entries[i]; fprintf(fp,"%s\t%d\t%d\t%lld\n",e->plate,(int)e->vehicle_type,(int)e->preferred_zone,(long long)e->joined_at);} fclose(fp); return true;
}

bool queue_load(WaitingQueue *queue, const char *path) {
    if (!queue || !path) return false;
    FILE *fp=fopen(path,"r");
    if(!fp) return false;
    char magic[64]; int count=0; if(fscanf(fp,"%63s %d\n",magic,&count)!=2 || strcmp(magic,QUEUE_MAGIC)!=0 || count<0 || count>MAX_QUEUE_ENTRIES){fclose(fp);return false;}
    WaitingQueue loaded; queue_init(&loaded);
    for(int i=0;i<count;i++){int type,zone; long long joined; char plate[MAX_PLATE_LEN]; if(fscanf(fp,"%20s\t%d\t%d\t%lld\n",plate,&type,&zone,&joined)!=4 || type<0 || type>=VEHICLE_TYPE_COUNT || zone<0 || zone>=ZONE_COUNT){fclose(fp);return false;} QueueEntry *e=&loaded.entries[loaded.count++]; safe_strcpy(e->plate,sizeof(e->plate),plate); e->vehicle_type=(VehicleType)type; e->preferred_zone=(ParkingZone)zone; e->joined_at=(time_t)joined;}
    fclose(fp); *queue=loaded; return true;
}
