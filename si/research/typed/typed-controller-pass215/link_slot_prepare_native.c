/* Software-only prefix of link event type 1, stops before mode branch and
 * any actual link operation. Callers must ensure other slot has no active
 * associated object (otherwise the original invokes unqualified callbacks). */
#include <stdint.h>
extern void *memset(void *,int,unsigned);
extern uint8_t link_table[];
extern uint8_t link_config[];
unsigned native_link_slot_prepare(uint8_t *peer,unsigned type){
    for(unsigned i=0;i<2;++i){
        uint8_t *s=link_table+144*i;
        if(*(uint16_t*)(s+88))continue;
        memset(s,0,144);
        *(uint16_t*)(s+88)=48+i;
        *(uintptr_t*)(s+32)=(uintptr_t)(s+32);
        *(uintptr_t*)(s+36)=(uintptr_t)(s+32);
        *(uintptr_t*)(s+116)=(uintptr_t)peer;
        s[42]=(uint8_t)type;
        peer[17]=0;
        s[45]=link_config[146]&7;
        *(uint32_t*)(s+80)=0;
        return i;
    }
    return 2; /* original next boundary is failure callback, not executed */
}
