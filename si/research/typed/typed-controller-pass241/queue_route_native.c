#include <stdint.h>
extern void local_irq_disable_native(void),local_irq_enable_native(void);
/* Intents only. Stop before timer or packet callback. */
unsigned native_queue_select_scope(uint8_t *record,uint8_t *p,uint32_t *intent){
 unsigned timer=*(uint16_t *)(record+10);if(timer){intent[0]=timer;intent[1]=10000;return 1;}
 unsigned kind=p[10];if(kind==3){intent[0]=(uintptr_t)record;intent[1]=(uintptr_t)p;return 2;}
 if((*(uint8_t **)(record+116))[17]){intent[0]=(uintptr_t)p;return 3;}
 intent[0]=kind;return 4;
}
unsigned native_queue_header_scope(uint8_t *record,uint8_t *p,unsigned id,uint32_t *intent){
 local_irq_disable_native();
 if(id==*(uint16_t *)(record+14)&&record[6]){p[14]=1;*(uint16_t *)(p+12)=257;intent[0]=*(uint32_t *)(record+24);return 1;}
 return 0; /* handoff to ready-list continuation under IRQ lock */
}
void native_queue_ready_append(uint8_t *record,uint8_t *p){
 uint8_t *head=record+32,*prev=*(uint8_t **)(head+4);*(uint8_t **)(head+4)=p;*(uint8_t **)p=head;*(uint8_t **)(p+4)=prev;*(uint8_t **)prev=p;local_irq_enable_native();
}
