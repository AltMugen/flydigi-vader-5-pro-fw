#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t router_globals[];
extern uint8_t router_scratch[];
extern uint8_t *router_buffer;
uint8_t *native_router_lookup(unsigned key){
 if(!router_globals[34])return 0;
 uint8_t *head=router_globals+36;
 for(uint8_t *node=*(uint8_t **)head;node!=head;node=*(uint8_t **)node){if(*(uint16_t *)(node+68)==key)return node-44;}
 return 0;
}
/* Diagnostic route markers: never invoke unknown scheduler or callback. */
unsigned native_router_scope(unsigned raw,const uint8_t *data){
 unsigned code=raw;
 if((raw&0xfc00)==0x2000)code=raw&~0xfc00u;
 if((code&0xfc00)==0xf800)code&=~0xfc00u;
 switch(code){case 22:case 25:case 26:case 27:case 34:case 1053:case 131:case 132:case 1030:break;default:return 1;}
 if(code==131&&!data)return 3;
 uint8_t *p=native_router_lookup((unsigned)data[0]|(unsigned)data[1]<<8);
 if(!p)return 2;
 switch(code){
 case 22:memcpy(router_scratch,data,2);return p[53]==1?3:4;
 case 25:if(p[53]==1)return 3;memcpy(router_scratch+2,data,28);return 5;
 case 26:if(p[53]!=1)return 3;memcpy(router_scratch+30,data,18);return 4;
 case 27:return p[53]!=1?3:6;
 case 34:if((p[52]&~1)!=6)return 3;memcpy(router_scratch+53,data,6);return 4;
 case 1053:return 5;
 case 131:return 6;
 case 132:return 7;
 case 1030:return (p[52]&~1)!=6?3:5;
 default:return 1;
 }
}
unsigned native_router_store15(const uint8_t *p){if(router_buffer[0])return 12;memcpy(router_buffer+8,p,15);return 0;}
unsigned native_router_clear_slot(const uint8_t *p,unsigned offset){uint8_t *buffer=router_buffer;uint8_t *owner=*(uint8_t **)(buffer+4);for(unsigned i=0;i<32;++i)buffer[offset+i]=0;buffer[offset]=p[0];memcpy(buffer+offset+1,p+1,p[0]);return owner&&*(uint32_t *)owner?1:0;}
