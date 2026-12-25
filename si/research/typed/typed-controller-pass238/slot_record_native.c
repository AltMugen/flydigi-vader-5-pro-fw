#include <stdint.h>
extern void *memset(void *,int,unsigned);
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern uint8_t slot_state[],calibration_state[];
extern uint32_t native_gain_low(unsigned),native_gain_high(unsigned);
void native_slot_level(uint8_t *record,unsigned adjust,unsigned value){
 uint32_t x=*(uint32_t *)(record+112);
 if(!adjust)x=value;
 else {unsigned signal=*(uint16_t *)(record+134);if(signal<=799)++x;else if(signal>=1101)x+=255;}
 int n=(int8_t)x;if(n<0)n=0;else if(n>=15)n=15;
 *(uint32_t *)(record+112)=(unsigned)n;
}
void native_slot_gain(uint8_t *record,unsigned value){if(value>=9)value=9;*(uint32_t *)(record+108)=native_gain_low(value);*(uint32_t *)(record+116)=native_gain_high(value);}
static inline __attribute__((always_inline)) void half(uint8_t *p,unsigned off,unsigned v){*(uint16_t *)(p+off)=(uint16_t)v;}
uint8_t *native_slot_take(void){
 local_irq_disable_native();
 unsigned flags=slot_state[5126],id=0;while(id<3&&(flags&(1u<<id)))++id;
 if(id==3){local_irq_enable_native();return 0;}
 slot_state[5126]=(uint8_t)(flags|(1u<<id));
 uint8_t *p=slot_state+368+id*180;((uint32_t *)(slot_state+5112))[id]=0;memset(p,0,180);
 half(p,32,16400);half(p,34,16400);half(p,76,131);half(p,78,131);half(p,18,1021);half(p,36,24583);half(p,38,24583);half(p,84,5140);half(p,86,7453);half(p,88,8300);
 uint32_t value=(0u-*(uint16_t *)(calibration_state+16))<<20;*(int32_t *)(p+124)=(int32_t)value/24000;
 native_slot_level(p,0,15);native_slot_gain(p,15);local_irq_enable_native();return p;
}
