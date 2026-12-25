/* Explicit software-only continuations of the previously qualified list
 * preparation. Both stop before external callback/packet queue, no allocation. */
#include <stdint.h>
extern uint8_t game[];
extern void native_list_join(uint8_t *,uint8_t *),native_list_append(uint8_t *,uint8_t *);
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline __attribute__((always_inline)) uint32_t get32(const uint8_t *p){return *(const uint32_t*)p;}
static inline __attribute__((always_inline)) void put32(uint8_t *p,uint32_t v){*(uint32_t*)p=v;}
void native_app_flush_prepare(const uint8_t *record){
    uint8_t *head=game+3260,*owner=*(uint8_t*const*)(record+116);
    for(uint8_t *p=*(uint8_t**)head;p!=head;){uint8_t *next=*(uint8_t**)p;unsigned type=p[10];unsigned move=type==3?get32(p+20)==0:type!=2||get16(p+34)==get16(record+14);
        if(move){native_list_join(next,*(uint8_t**)(p+4));native_list_append(p,owner+232);}p=next;}
}
unsigned native_app_allocated_prepare(uint8_t *packet,uint8_t *request,const uint8_t *items){
    if(!packet)return 0;packet[26]=6;packet[27]=1;packet[28]=0;put32(packet+32,0);unsigned count=game[1970],remaining=request[0];
    while(remaining>=3&&count<=11){put32(game+1984+4*count,get32(items+4));items+=12;count++;remaining--;game[1970]=(uint8_t)count;request[0]=(uint8_t)remaining;}
    if(!count)put16(packet+8,12);else{packet[36]=1;packet[37]=(uint8_t)count;for(unsigned i=0;i<count;i++)put32(packet+40+4*i,get32(game+1984+4*i));put16(packet+8,count*4+16);}return 1;
}
