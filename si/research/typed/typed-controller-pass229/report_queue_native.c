#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t game[];
/* Actual wrap-safe controller integer helper, preserves stock signed tests. */
uint32_t native_report_delta(uint32_t from,uint32_t to){return (int32_t)to>=(int32_t)from?(to-from)&0x0ffffffeu:0x08000000u-from+to;}
unsigned native_report_newer(uint32_t next,uint32_t previous){uint32_t x=next;if((int32_t)next<=(int32_t)previous)x+=0x08000000u;return (int32_t)(x-previous)<69120000;}
void native_report_header(const uint8_t *state,uint8_t *out){const uint8_t *owner=*(uint8_t *const*)(state+116),*inner=*(uint8_t *const*)(owner+228);out[0]=(inner[12]>>3)&1;out[1]=(inner[13]>>6)&1;out[2]=(inner[33]>>7)&1;out[3]=(inner[32]>>7)&1;*(uint32_t *)(out+36)=*(const uint32_t *)(owner+100);}
/* Caller supplies a sampled synthetic clock value: no physical clock access. */
void native_report_after_clock(const uint8_t *owner,uint8_t *out,uint32_t now){uint32_t d=native_report_delta(*(const uint32_t *)(owner+60),now);*(uint16_t *)(out+4)=(int32_t)d/800;memcpy(out+8,owner+29,10);memcpy(out+20,*(uint8_t *const*)(owner+228)+60,16);*(uint32_t *)(out+40)=0;*(uint16_t *)(out+18)=0;*(uint16_t *)(out+6)=0;}
unsigned native_report_get_scope(const uint8_t *state,uint8_t *out){
 if(!(game[3138]&1)){if(!game[3155])return 0;memcpy(out,state+40,48);return 48;}
 uint32_t *v=(uint32_t *)(game+3244);if(!*v){unsigned n=game[3156];*v=n*3+(n>>1);return 1;}*(uint32_t *)out=*v;return 4;
}
unsigned native_report_set_scope(uint8_t *state,const uint8_t *in,unsigned size){
 if(size!=4){uint8_t keep=state[77];memcpy(state+40,in,48);if(keep)state[77]=keep;return 0;}
 uint32_t *v=(uint32_t *)(game+3244);if(*v)return 0;*v=*(const uint32_t *)in;return 1;
}
/* Preallocated finite queue. Stop immediately before unknown free after
 * unlinking, marking scope exit explicitly; no real allocator called. */
unsigned native_queue_cleanup_scope(void){uint8_t *head=game+3260;
 for(uint8_t *p=*(uint8_t **)head;p!=head;p=*(uint8_t **)p){
  if(p[16]&1)continue;
  for(;;){if(*(uint32_t *)(p+20)==*(uint32_t *)(game+1976)){uint8_t *next=*(uint8_t **)p,*prev=*(uint8_t **)(p+4);*(uint8_t **)(next+4)=prev;*(uint8_t **)prev=next;return 1;}
   if(!--game[1971])break;*(uint32_t *)(game+1976)=*(uint32_t *)(game+1980);
  }
 }
 return 0;
}
