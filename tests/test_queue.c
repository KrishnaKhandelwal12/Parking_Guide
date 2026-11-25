#include "parking.h"
#include "queue.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static int fails=0;
#define CHECK(x,msg) do{if(x)printf("PASS: %s\n",msg);else{printf("FAIL: %s\n",msg);fails++;}}while(0)

int main(void){
 ParkingLot lot; WaitingQueue q; parking_lot_init(&lot,40); queue_init(&q);
 /* Make every normal CAR-compatible slot unavailable, leaving motorcycle slots irrelevant. */
 for(int i=0;i<lot.total_slots;i++){ParkingSlot *s=&lot.slots[i];if(!s->is_emergency && is_type_compatible(s->vehicle_type,VEHICLE_CAR) && s->state==SLOT_AVAILABLE) slot_transition(&lot,s->id,SLOT_OCCUPIED);}
 int pos=0; CHECK(queue_join(&q,&lot,"uk 07 ab 1234",VEHICLE_CAR,ZONE_A,&pos)==PARK_OK && pos==1,"join full compatible queue at #1");
 CHECK(queue_join(&q,&lot,"UK07AB1234",VEHICLE_CAR,ZONE_A,&pos)==PARK_ERR_ALREADY_IN_QUEUE,"duplicate plate rejected");
 CHECK(queue_join(&q,&lot,"UK07CD5678",VEHICLE_CAR,ZONE_A,&pos)==PARK_OK && pos==2,"second vehicle gets #2");
 CHECK(queue_position(&q,"uk07cd5678")==2,"position lookup normalized");
 CHECK(queue_save(&q,"/tmp/parking_queue_test.dat"),"queue saves"); WaitingQueue loaded; queue_init(&loaded); CHECK(queue_load(&loaded,"/tmp/parking_queue_test.dat") && loaded.count==2,"queue restores");
 CHECK(queue_leave(&loaded,"UK07AB1234")==PARK_OK && queue_position(&loaded,"UK07CD5678")==1,"leave shifts queue position");
 /* Free one compatible slot and promote earliest compatible queued vehicle. */
 int freed=-1; for(int i=0;i<lot.total_slots;i++){ParkingSlot *s=&lot.slots[i];if(!s->is_emergency && is_type_compatible(s->vehicle_type,VEHICLE_CAR) && s->state==SLOT_OCCUPIED){slot_transition(&lot,s->id,SLOT_AVAILABLE);freed=s->id;break;}}
 CHECK(freed>0,"freed a compatible slot"); int promoted=queue_process(&loaded,&lot,time(NULL),600); CHECK(promoted==1 && loaded.count==0,"queue auto-promotes one vehicle");
 int found=0; for(int i=0;i<lot.total_slots;i++)if(lot.slots[i].state==SLOT_RESERVED && strcmp(lot.slots[i].reserved_plate,"UK07CD5678")==0)found=1; CHECK(found,"promoted vehicle owns backend reservation");
 remove("/tmp/parking_queue_test.dat"); printf("Queue tests: %s\n",fails?"FAILED":"PASSED"); return fails?1:0;
}
