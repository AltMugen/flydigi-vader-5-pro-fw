/* Scoped software record operations from the 24-case original dispatcher.
 * Entries with external state, link operations or unqualified calls are not
 * included. Inputs are explicit rather than an ambiguous variadic ABI. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline __attribute__((always_inline)) void put32(uint8_t*p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
void native_link_record_dispatch(uint8_t *record,unsigned command,uintptr_t arg,uintptr_t extra){
    switch(command){
    case 0:memcpy(record+428,(const void*)arg,8);break;
    case 1:memcpy(record+436,(const void*)arg,16);break;
    case 2:{const uint8_t *address=(const uint8_t*)extra;put16(record+6,get16(record+6)|8);record[360]=(uint8_t)arg!=0;memcpy(record+361,address,6);memcpy(record+82,address,6);break;}
    case 9:{const uint8_t *address=(const uint8_t*)extra;put16(record+60,(get16(record+60)&0x7e)|0x11|((uint8_t)arg!=0?0x100:0));memcpy(record+62,address,6);put16(record+8,get16(record+8)&~8u);break;}
    case 10:record[417]=(uint8_t)arg;if(!(uint8_t)arg){put32(record+420,0);record[418]=0;}break;
    case 11:record[416]=(uint8_t)arg;if(!(uint8_t)arg){put32(record+424,0);record[419]=0;}break;
    case 13:{const uint8_t *address=(const uint8_t*)extra;put16(record+6,get16(record+6)&~8u);record[360]=(uint8_t)arg!=0;memcpy(record+361,address,6);memcpy((void*)(uintptr_t)(61920u+get16(record+18)),address,6);memcpy((void*)(uintptr_t)(61920u+get16(record+20)),address,6);break;}
    case 19:*(uint32_t*)arg=*(uintptr_t*)(record+392)==(uintptr_t)(record+392);break;
    case 15:put16(record+490,(uint16_t)arg);break;
    case 17:record[500]=(uint8_t)arg;break;
    case 18:record[501]=(uint8_t)arg;break;
    case 21:case 22:{const uint8_t *src=(const uint8_t*)arg;unsigned offset=command==21?526:558;memcpy(record+offset+1,src+1,src[0]);record[offset]=src[0];record[590]=1;break;}
    case 23:put16(record+346,(uint16_t)arg);break;
    default:break;
    }
}
