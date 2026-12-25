/* Pure finite RAM record matching and allocator budget query. No actual
 * allocation, link scheduling or device operation. */
#include <stdint.h>
extern uint8_t link_table[],budget_config[],lbuf_state[],game[];
extern void local_irq_disable_native(void),local_irq_enable_native(void);
static inline __attribute__((always_inline)) uint16_t le16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
uint8_t *native_link_find(uintptr_t peer){for(unsigned i=0;i<2;i++){uint8_t *p=link_table+144*i;if(*(uintptr_t*)(p+116)==peer)return p;}return 0;}
unsigned native_link_has_pending(void){for(unsigned i=0;i<2;i++)if(*(uint32_t*)(link_table+144*i+124))return 1;return 0;}
/* Diagnostic-only invalid record boundary: no nonreturning original failure
 * callback is invoked; valid records have ordinary full-return semantics. */
unsigned native_link_state_update(uintptr_t peer,unsigned enabled){
    uint8_t *p=native_link_find(peer);if(!p)return 0;uint8_t *state=*(uint8_t**)(p+132);uint32_t *flags=(uint32_t*)(p+80);*flags&=~32u;
    if(enabled){state[11]=3;p[43]=1;state[15]=1;}else{p[0]=p[42]==0;p[42]=p[0];*flags|=8192;state[11]=2;state[15]=1;}return 1;
}
unsigned native_link_phase(uintptr_t peer,uint32_t value){
    uint8_t *p=native_link_find(peer);if(!p||native_link_has_pending()||p[75]!=2)return 0;uint8_t *s=*(uint8_t**)(p+120);if(!s)return 0;if(s[4]&2)value^=0x4000000u;
    uint32_t period=le16(s+8);return (period-value%period+le16(s+6)+2u*le16(s+10))%period;
}
unsigned native_lbuf_capacity(unsigned payload){
    local_irq_disable_native();unsigned align=lbuf_state[24],overhead=le16(lbuf_state+26)+28;unsigned n=(payload+((overhead+align-1)&~(align-1))+align-1)&~(align-1);unsigned total=0;uint8_t *head=lbuf_state+12;
    for(uint8_t *p=*(uint8_t**)head;p!=head;p=*(uint8_t**)p)total+=*(uint32_t*)(p+8)/n;local_irq_enable_native();return total;
}
unsigned native_link_budget(unsigned index,unsigned payload){
    uint8_t *entry=budget_config+4*index;unsigned limit=0,size=payload+32;
    if(entry[0]){int32_t cap=(int32_t)(12288u*entry[0]/100u)-(int16_t)le16(entry+2);if(cap<=(int32_t)(size+size/2))return 0;limit=(unsigned)cap;}
    unsigned n=native_lbuf_capacity(size)*payload;if(limit&&n>=limit)n=(limit/size)*size;return n;
}
/* Diagnostic-only readiness reset preparation; callback route intentionally
 * retains original IRQ scope, never used on hardware. */
unsigned native_readiness_reset_prepare(void){local_irq_disable_native();if(game[1184]&1){game[1184]=0;*(uint32_t*)(game+416)=0;return 1;}local_irq_enable_native();return 0;}
