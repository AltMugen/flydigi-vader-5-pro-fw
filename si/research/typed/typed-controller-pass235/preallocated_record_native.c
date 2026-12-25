#include <stdint.h>
extern void *memset(void *,int,unsigned);
extern uint8_t pool_state[],record_pool[],calibration_state[];
extern uint32_t native_gain_low(unsigned),native_gain_high(unsigned);
static inline __attribute__((always_inline)) void half(uint8_t *p,unsigned off,unsigned v){*(uint16_t *)(p+off)=(uint16_t)v;}
static inline __attribute__((always_inline)) void word(uint8_t *p,unsigned off,uint32_t v){*(uint32_t *)(p+off)=v;}
/* Previously allocated record; no allocation or hardware access. */
void native_record_init_fields(uint8_t **slot,uint8_t *scratch){
 uint8_t *p=*slot;
 half(p,0,0);half(p,2,0);half(p,4,54152);half(p,72,0);half(p,74,20967);half(p,10,48854);half(p,12,36489);half(p,68,21845);half(p,70,85);half(p,8,552);half(p,18,1);half(p,20,1);
 half(p,98,*(uint16_t *)(p+98)|6);p[102]&=~1u;p[103]&=~1u;p[464]=(*(uint16_t *)(p+316)>>8)&63;
 unsigned gain=*(uint16_t *)calibration_state>>12;if(gain>=9)gain=9;p[463]=gain;
 word(p,288,native_gain_low(gain));word(p,296,native_gain_high(gain));uint32_t scaled=(0u-*(uint16_t *)(calibration_state+16))<<20;word(p,304,(int32_t)scaled/24000);
 half(p,96,282);half(p,94,26);half(p,14,0);half(p,16,0);half(p,22,0);half(p,26,1);half(p,24,0);half(p,28,1);half(p,54,255);half(p,92,33429);half(p,60,0);half(p,76,0);half(p,78,0);half(p,80,0);memset(scratch,255,5);
}
void native_record_init_lists(uint8_t **slot,void *prior){
 uint8_t *p=*slot;*(void **)(p+484)=prior;pool_state[8512]++;
 uint8_t *q=p+376;memset(q,0,16);word(q,16,(uintptr_t)(q+16));word(q,20,(uintptr_t)(q+16));word(q,24,(uintptr_t)(q+24));word(q,28,(uintptr_t)(q+24));word(q,32,(uintptr_t)(q+32));word(q,36,(uintptr_t)(q+32));
}
uint8_t *native_record_pool_take_scope(void){
 for(unsigned i=0;i<2;++i){uint8_t *p=record_pool+596*(i+1);if(p[592])continue;memset(p,0,596);p[592]=1;return p;}
 return 0; /* fatal callback excluded */
}
void native_record_mark_scope(unsigned slot,unsigned prior){((uint16_t *)pool_state)[slot]=(uint16_t)(prior|32768);}
void native_record_clear_scope(uint8_t **slot){(*slot)[338]=0;}
