#include <stdint.h>
static inline __attribute__((always_inline)) uint32_t rd(const uint8_t*p,unsigned i){return *(const uint32_t*)(p+i);}
static inline __attribute__((always_inline)) void wr(uint8_t*p,unsigned i,uint32_t v){*(uint32_t*)(p+i)=v;}
extern uint8_t timer_base[];
/* Diagnostic pre/post-callback contexts; external scheduling remains outside scope. */
unsigned native_timer_gate(uint8_t *node){if(node[27]&1)return 1;if((int32_t)rd(timer_base,8)<(int32_t)rd(node,20))return 2;node[30]=1;return 0;}
void native_timer_intent(const uint8_t*node,uint32_t *intent){intent[0]=rd(node,16);intent[1]=(*(const uint16_t*)(node+28))|0x300000;intent[2]=3;intent[3]=rd(node,8);intent[4]=1;intent[5]=rd(node,12);}
unsigned native_timer_after(uint8_t*node,unsigned result){node[30]=0;if(result==21)return 1;if(result==4||result==14)return 2;if(result)return 3;uint32_t flags=rd(node,24);if(flags&0x2000000)return 4;wr(node,20,rd(timer_base,8)+(flags&0xffffff)/10u);return 5;}
void native_timer_retry_intent(uint8_t*node,uint32_t*intent){wr(node,16,31541391);intent[0]=31541391;intent[1]=(*(uint16_t*)(node+28))|0x300000;intent[2]=3;}
uint32_t native_timer_minimum(const uint8_t*head){const uint8_t*p=(const uint8_t*)rd(head,0);uint32_t minimum=UINT32_MAX;while(p!=head){uint32_t v=rd(p,20);if(v<minimum)minimum=v;p=(const uint8_t*)rd(p,0);}return minimum;}
void native_timer_schedule_intent(uint32_t minimum,uint32_t*intent){if(minimum==UINT32_MAX){intent[0]=0;return;}int32_t d=(int32_t)(minimum-rd(timer_base,8));intent[0]=31820;intent[1]=d<1?2:(uint32_t)d;}
