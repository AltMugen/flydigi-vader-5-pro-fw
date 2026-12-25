#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t router_globals[],base_config[],record_keys[],router_reset[],board_config[];
extern const uint8_t record_defaults[4];
static inline __attribute__((always_inline)) void self(uint8_t *p){*(uint8_t **)p=p;*(uint8_t **)(p+4)=p;}
void native_router_reset(void){router_reset[0]=0;self(base_config+148);}
unsigned native_router_start_scope(void){
 uint8_t *h=router_globals+36;*(uint8_t **)router_globals=router_globals+44;self(h);native_router_reset();self(base_config+160);
 unsigned a=*(uint16_t *)record_keys,b=*(uint16_t *)(record_keys+2);a=!a||a>=251?251:a;b=!b||b>=2120?2120:b;
 *(uint16_t *)(record_keys+4)=a;*(uint16_t *)(record_keys+6)=b;return 512; /* prior to unknown callback */
}
void native_router_start_tail(void){
 memcpy(base_config+34,record_defaults,4);
 base_config[50]=board_config[8];*(uint16_t *)(base_config+52)=*(uint16_t *)(board_config+16);base_config[64]=8;*(uint16_t *)(base_config+66)=27;
}
void native_start_list_append(uint8_t *node,uint8_t *head){uint8_t *prev=*(uint8_t **)(head+4);*(uint8_t **)(head+4)=node;*(uint8_t **)node=head;*(uint8_t **)(node+4)=prev;*(uint8_t **)prev=node;}
uint8_t *native_start_list_init(uint8_t *base,unsigned size){
 unsigned pad=(4-((uintptr_t)base&3))&3;base+=pad;size-=pad;
 *(uint16_t *)(base+28)=(uint16_t)(65500+size);*(uint32_t *)(base+16)=0x5a5a5a5a;*(uint32_t *)(base+32)=0x5a5a5a5a;self(base);self(base+8);native_start_list_append(base+20,base+8);return base;
}
/* Prior allocation is a supplied valid scratch packet, never performed here. */
unsigned native_dispatch_prepare(uint8_t *node,uint8_t *packet,unsigned last){
 uint16_t n=*(uint16_t *)(node+32);node[38]=1;packet[26]=12;packet[28]=node[36];memcpy(packet+32,node+40,n);
 packet[3]=last?52:51;packet[29]=last?1:0;*(uint16_t *)(packet+8)=n+8;*(uint16_t *)(packet+24)=n+4;return 1;
}
unsigned native_dispatch_scan_scope(uint8_t *head,uint8_t *flag,uint32_t *intent){
 unsigned waiting=0;
 for(uint8_t *p=*(uint8_t **)head;p!=head;p=*(uint8_t **)p){
  if(p[39])continue;if(p[38]){++waiting;continue;}
  if(waiting<=2){intent[0]=(uintptr_t)p;intent[1]=waiting;return 1;}
 }
 if(*flag){intent[0]=2;return 2;}return 0;
}
