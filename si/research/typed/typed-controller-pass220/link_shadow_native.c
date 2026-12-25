/* Software shadow-table calculations only; no physical radio registers. */
#include <stdint.h>
extern uint8_t radio_slots[],link_state_flag[],gain_limit[];
extern const uint32_t gain_low[10],gain_high[10];
extern void local_irq_disable_native(void),local_irq_enable_native(void);
void native_slot_even_set(void){uint16_t *p=(uint16_t*)radio_slots;for(unsigned i=0;i<16;i++)p[i]=(i&1)?p[i]&~0x1000u:p[i]|0x1000u;}
void native_slot_odd_set(void){uint16_t *p=(uint16_t*)radio_slots;for(unsigned i=0;i<16;i++)p[i]=(i&1)?p[i]|0x1000u:p[i]&~0x1000u;}
void native_slot_all_clear(void){uint16_t *p=(uint16_t*)radio_slots;for(unsigned i=0;i<16;i++)p[i]&=~0x1000u;}
void native_slot_bit_set(unsigned bit,unsigned on){uint16_t *p=(uint16_t*)radio_slots;uint16_t mask=(uint16_t)(1u<<bit);for(unsigned i=0;i<16;i++)p[i]=on?p[i]|mask:p[i]&~mask;}
void native_link_flag_update(unsigned enable){
    local_irq_disable_native();uint8_t prev=link_state_flag[0];
    if(enable){link_state_flag[0]=prev|1;if(!(prev&2)){unsigned mode=radio_slots[5127];if(mode==1)native_slot_even_set();else if(mode==0)native_slot_odd_set();else native_slot_all_clear();}}
    else{link_state_flag[0]=prev&~1u;native_slot_bit_set(12,1);}
    local_irq_enable_native();
}
uint32_t native_gain_low(unsigned n){return gain_low[n>=9?9:n];}
uint32_t native_gain_high(unsigned n){return gain_high[n>=9?9:n];}
unsigned native_gain_shadow(uint8_t *record,unsigned relative,unsigned value){
    uint8_t *p=record+184;if(relative)value+=p[0];p[0]=(uint8_t)value;int8_t x=(int8_t)value;unsigned result=0;
    if(x<0){value=0;p[0]=0;result=1;}else if(x>=10){value=9;p[0]=9;result=2;}
    unsigned limit=*(uint16_t*)gain_limit&15u;if((int8_t)value>=(int)limit){value=limit;p[0]=(uint8_t)limit;result=2;}
    uint8_t *state=*(uint8_t**)(p+44);*(uint32_t*)(state+108)=native_gain_low((uint8_t)value);*(uint32_t*)(state+116)=native_gain_high((uint8_t)value);return result;
}
