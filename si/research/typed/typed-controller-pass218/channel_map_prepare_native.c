/* Software-only map preparation; does not execute or offer any MMIO write.
 * Allocation failure is returned at the original pre-failure boundary. */
#include <stdint.h>
extern uint8_t slot_records[];
extern unsigned native_slot_lookup(uintptr_t pointer);
extern void *memset(void *,int,unsigned);
unsigned native_channel_map_prepare(uintptr_t descriptor,const uint8_t map[10],uint8_t *count){
    unsigned slot=native_slot_lookup(descriptor);
    if(slot==255){for(slot=0;slot<3;slot++)if(!slot_records[5108+slot])break;if(slot==3)return 255;unsigned idx=(descriptor-(uintptr_t)(slot_records+368))/180;slot_records[5108+slot]=(uint8_t)(1u<<idx);}
    uint8_t packed[10]={0};
    for(unsigned i=0;i<10;i++)for(unsigned j=0;j<8;j++)if(map[i]&(1u<<j))packed[i/2+5*(j&1)]|=(uint8_t)(1u<<(j/2+4*(i&1)));
    uint8_t *out=slot_records+32+80*(slot+1);memset(out,0,80);
    unsigned base=0;for(unsigned i=0;i<10;i++){for(unsigned bit=0;bit<8;bit++)if(packed[i]&(1u<<bit))*out++=(uint8_t)(base+2*bit);base=(i==4)?1:base+16;}
    unsigned n=0;for(unsigned i=0;i<10;i++)for(unsigned j=0;j<8;j++)n+=(map[i]>>j)&1;*count=(uint8_t)n;return slot;
}
