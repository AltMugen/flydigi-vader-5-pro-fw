#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint16_t setup_gain[],setup_slots[],setup_limits[];
static inline __attribute__((always_inline)) void half(uint8_t *p,unsigned k,unsigned v){*(uint16_t*)(p+k)=v;}
static inline __attribute__((always_inline)) void word(uint8_t *p,unsigned k,uint32_t v){*(uint32_t*)(p+k)=v;}
/* Preallocated diagnostic continuations; never invoke unqualified operations. */
void native_setup_record(uint8_t *p,const uint8_t *context,const uint8_t *record,unsigned flags){
 word(p,0,*(const uint32_t*)context);memcpy(p+4,context+4,7);p[11]=(flags>>7)&1;memcpy(p+12,record+25,6);p[53]=1;memcpy(p+18,record+37,22);
 unsigned gain=setup_gain[(p[39]>>5)&7];uint32_t count=(gain+500u)**(uint16_t*)(p+28);count*=1u+*(uint16_t*)(p+30);half(p,40,2*(count/800u)+2);
}
void native_setup_lists(uint8_t *p){
 word(p,220,(uintptr_t)(p+220));word(p,224,(uintptr_t)(p+220));word(p,228,(uintptr_t)(p+228));word(p,232,(uintptr_t)(p+228));word(p,124,(uintptr_t)(p+124));word(p,128,(uintptr_t)(p+124));word(p,236,(uintptr_t)(p+236));word(p,240,(uintptr_t)(p+236));p[52]=6;
}
unsigned native_setup_slot(uint8_t *p){unsigned mask=setup_slots[0];unsigned i=0;while(i<16&&(mask&(1u<<i)))i++;if(i==16)return 0;setup_slots[0]=mask|(1u<<i);half(p,112,0x50|i);half(p,276,setup_limits[0]);half(p,278,251);half(p,288,setup_limits[1]);half(p,290,2120);half(p,280,64);half(p,282,27);half(p,292,328);half(p,294,328);return 1;}
void native_setup_slot_after(void){((uint8_t*)setup_slots)[2]--;}
