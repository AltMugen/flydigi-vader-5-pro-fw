#include <stdint.h>
extern uint8_t session_list[],session_config[],session_active[],session_rates[];
static inline __attribute__((always_inline)) void half(uint8_t*p,unsigned k,unsigned v){*(uint16_t*)(p+k)=v;}
static inline __attribute__((always_inline)) void word(uint8_t*p,unsigned k,uint32_t v){*(uint32_t*)(p+k)=v;}
static inline __attribute__((always_inline)) uint32_t rd(const uint8_t*p,unsigned k){return *(const uint32_t*)(p+k);}
/* Diagnostic continuations. Inputs represent prior already acquired RAM context. */
unsigned native_session_count(uint32_t flags,uint32_t *intent){unsigned count=0;uint8_t *head=session_list;uint8_t *p=(uint8_t*)rd(head,0);while(p!=head){count+=rd(p,228)!=0;p=(uint8_t*)rd(p,0);}intent[0]=(flags&0x8000)?(uint16_t)(flags<<1):0;intent[1]=*(uint16_t*)(session_config+62);return count>1;}
void native_session_fields(uint8_t *p,const uint32_t *params,uint32_t *intent){unsigned code=params[0],prior=params[1],interval=params[2],flags=params[4];void *owner=(void*)params[3];
 p[1]=prior;p[6]=session_rates[code*2];half(p,40,rd(session_config,76));p[80]=code;word(p,100,flags);word(p,108,(uintptr_t)owner);p[7]=0;word(p,112,31585844);intent[0]=interval*1000u;intent[1]=625;intent[2]=intent[0]/625;
}
void native_session_base(uint8_t*p,void *owner){p[1]=0;half(p,56,0);word(p,120,(uintptr_t)owner);p[6]=0;p[7]=1;p[8]=0;p[0]=1;half(p,70,4);half(p,72,32);p[67]=1;p[68]=1;word(p,88,31594200);p[64]=1;session_list[99]|=4;}
void native_session_tail(uint8_t*p,uint8_t*owner,const uint32_t*params){void *prior=(void*)params[0];unsigned mode=params[1],status=params[2];unsigned v=(unsigned)session_config[97]<<8;half(owner,20,v|16386);half(owner,22,v|16402);p[1]=status;p[0]=mode;word(p,268,(uintptr_t)prior);word(p,300,(uintptr_t)(owner-12));half(p,278,2);half(p,280,26);p[275]=mode;p[276]=mode;word(p,296,31594192);p[272]=mode;session_list[99]|=8;}
