#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t link_config[],link_dispatch[];
static inline __attribute__((always_inline)) unsigned h(const uint8_t *p,unsigned n){return *(const uint16_t *)(p+n);}
void native_record_address(uint8_t *p,unsigned on,const uint8_t *in){p[367]=(on!=0);memcpy(p+368,in,6);for(unsigned i=0;i<6;++i)p[76+i]=in[i];}
/* Diagnostic intent records only; actual callback not called. */
unsigned native_link_notice3(const uint8_t *state,const uint8_t *reason,unsigned kind,uint32_t *intent){
 unsigned value=0;if(kind>3||((kind==1||kind==2)&&!reason))return 0;
 if(kind==1||kind==2)value=reason[25+kind];else if(kind==3)value=26;
 intent[0]=3;intent[1]=31548427;intent[2]=value;intent[3]=h(state,112);intent[4]=h(state,28);intent[5]=h(state,30);intent[6]=h(state,32);return 1;
}
unsigned native_link_notice4(const uint8_t *state,const uint8_t *reason,unsigned kind,uint32_t *intent){
 if(kind!=0&&kind!=3)return 0;intent[0]=4;intent[1]=31540888;intent[2]=kind==3?26:0;intent[3]=h(state,112);intent[4]=reason?(uintptr_t)(reason+26):0;return 1;
}
unsigned native_link_notice8(const uint8_t *state,const uint8_t *reason,unsigned kind,uint32_t *intent){
 if(link_config[145]||kind>4||((kind==1||kind==2)&&!reason))return 0;
 unsigned value=kind==1||kind==2?reason[25+kind]:kind==3?26:kind==4?34:0;
 intent[0]=8;intent[1]=31540748;intent[2]=value;intent[3]=h(state,112);intent[4]=state[59]!=0;return 1;
}
void native_link_notice7(const uint8_t *state,uint32_t *intent){intent[0]=7;intent[1]=31548443;intent[2]=h(state,112);intent[3]=h(state,284);intent[4]=h(state,296);intent[5]=h(state,286);intent[6]=h(state,298);}
unsigned native_link_packet_scope(const uint8_t *state,uint8_t *record,uint32_t *intent){
 unsigned size=record[10];if(!size)return 0;record[21]=state[112];unsigned mode=(h(record,8)>>4)&3;
 if(mode==1||mode==2)record[22]=state[113]|(mode<<4);
 record[23]=size;record[24]=0;
 const uint8_t *handler=*(const uint8_t *const *)link_dispatch;
 intent[0]=2;intent[1]=(uintptr_t)(record+21);intent[2]=size+4;intent[3]=*(const uint32_t *)(handler+24);return 1;
}
