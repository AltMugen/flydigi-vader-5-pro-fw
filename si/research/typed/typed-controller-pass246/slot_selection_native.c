#include <stdint.h>
extern uint8_t calibration_state[];
extern const int8_t level_steps[];
extern const uint16_t selection_0[],selection_1[],selection_2[],selection_3[];
extern void native_slot_level(uint8_t*,unsigned,unsigned);
void native_slot_next(uint8_t*p,uint8_t*index){unsigned n=(uint8_t)(*index+1u);if(n>5)n=0;uint32_t val=(int32_t)level_steps[n];*index=(uint8_t)n;native_slot_level(p,0,val);}
void native_calibration_apply(uint8_t*p){uint32_t value=(0u-*(uint16_t*)(calibration_state+16))<<20;*(int32_t*)(p+124)=(int32_t)value/24000;}
const uint16_t *native_selection_lookup(unsigned key,unsigned mode){const uint16_t*t;unsigned n;if(mode==3){t=selection_3;n=4;}else if(mode==2){t=selection_2;n=6;}else if(mode==0){t=selection_0;n=10;}else{t=selection_1;n=3;}unsigned i=0;while(i<n&&t[2*i+1]!=key)i++;if(i==n)--i;return t+2*i;}
