/* Diagnostic-only preallocated packet preparation. The bounded domain has
 * at most one eligible fragment, and no allocation or enqueue is executed.
 * Return identifies the original pending callback or fatal boundary. */
#include <stdint.h>
extern uint8_t game[];
extern void *memcpy(void *,const void *,unsigned);
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline __attribute__((always_inline)) uint32_t get32(const uint8_t*p){return *(const uint32_t*)p;}
static inline __attribute__((always_inline)) void put32(uint8_t*p,uint32_t v){*(uint32_t*)p=v;}
unsigned native_app_packet_prepare(uint8_t *packet){
    unsigned used=get16(packet+8),previous=0;uint8_t *head=game+3260;
    for(uint8_t *node=*(uint8_t**)head;node!=head;node=*(uint8_t**)node){
        unsigned f=node[16];if(!(f&1))break;unsigned total=get16(node+8),offset=get16(node+18);if(f&4){previous=0;if(total==offset)continue;}if(!(f&2)){unsigned value=get32(node+20);if(value)previous=value;continue;}
        unsigned aligned=(used+3)&~3u;uint8_t *p=packet+aligned;unsigned remaining=total-offset;unsigned take=remaining<659-aligned?remaining:659-aligned;
        p[24]=0;p[25]=node[10];put16(p+26,remaining);put16(p+28,offset);put32(p+36,get32(node+24));put32(p+32,get32(node+20));put32(p+40,previous);memcpy(p+44,node+32+offset,take);
        node[16]|=4;put16(node+18,offset+take);put32(packet+20,get32(node+24));used=aligned+take+20;
        if(offset+take<total){put16(packet+24,used-4);put16(packet+8,used);return packet[27]==1?257:258;}
        packet[3]=29;break;
    }
    packet[28]=1;put32(packet+32,get32(game+2036));packet[3]=31;put16(packet+8,used);put16(packet+24,used-4);return packet[27]==1?256:258;
}
