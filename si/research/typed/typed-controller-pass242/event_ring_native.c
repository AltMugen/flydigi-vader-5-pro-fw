#include <stdint.h>
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern unsigned native_ring_write20(void *,const uint8_t *);
extern uint8_t event_globals[];
void native_event_ring_init(uint8_t *r,uint8_t *buffer){
 *(uint32_t *)(r+24)=0;*(uint32_t *)(r+20)=0;*(uint8_t **)r=buffer;*(uint8_t **)(r+8)=buffer;*(uint8_t **)(r+12)=buffer;*(uint8_t **)(r+16)=buffer;*(uint8_t **)(r+4)=buffer+256;*(uint32_t *)(r+28)=256;*(uint32_t *)(r+32)=0;
}
int native_event_ring_init_scope(uint8_t *prior){*(uint8_t **)(event_globals+144)=prior;if(!prior)return -12;native_event_ring_init(prior,prior+36);return 0;}
/* 0 = ignored/complete, 1 = pre-callback intent, 2 = allocation boundary. */
unsigned native_event_ring_dispatch(const uint8_t *packet,uint32_t *intent){
 void *r=*(void **)(event_globals+144);if(!r)return 2;
 if(packet[0]==1){
  local_irq_disable_native();
  if((event_globals[131]|event_globals[132])&&packet[9]!=3){
   if(packet[9]==1){event_globals[133]=packet[10];local_irq_enable_native();return 0;}
   if(event_globals[133]==packet[10]){local_irq_enable_native();return 0;}
  }
  if(event_globals[131]|event_globals[132])event_globals[133]=255;local_irq_enable_native();
 }
 native_ring_write20(r,packet);
 uint32_t cb=*(uint32_t *)(event_globals+148);if(cb){intent[0]=cb;return 1;}return 0;
}
