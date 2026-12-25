#include <stdint.h>
static inline __attribute__((always_inline)) uint32_t word(const uint8_t*p,unsigned i){return *(const uint32_t*)(p+i);}
static inline __attribute__((always_inline)) unsigned half(const uint8_t*p,unsigned i){return *(const uint16_t*)(p+i);}
/* Diagnostic route decisions up to first unqualified call. */
unsigned native_record_gate(const uint8_t *state,const uint8_t *owner,uint32_t *intent){
 if(!state[2])return 1;
 if((owner[5]&64)&&state[1]==61&&(owner[3]&1)){intent[0]=word(owner,40);return 2;}return 0;
}
unsigned native_record_owner_flags(const uint8_t*owner){const uint8_t*src=(const uint8_t*)word(owner,48);uint8_t *dst=(uint8_t*)word(owner,40);dst[11]=src[7]&0xf;return word(dst,256)?0:1;}
unsigned native_record_intent(const uint8_t*owner,uint32_t*intent){const uint8_t*p=(const uint8_t*)word(owner,48);uint32_t dst=word(owner,40);if(!p[2]){intent[0]=dst;return 0;}intent[0]=p[0];intent[1]=dst+187;intent[2]=2;intent[3]=p[10];intent[4]=p[11];intent[5]=half(p,16);intent[6]=half(p,18);intent[7]=p[14];return 1;}
unsigned native_record_select(const uint8_t*state,const uint8_t*route,const uint8_t*cfg){unsigned type=state[8];if(type!=1&&type!=2)return 0;if((route[1]&4)&&(cfg[128]&4))return type==1?3:4;return type==1?1:2;}
unsigned native_record_retry(uint8_t*state,uint8_t*owner,uint8_t*counter){unsigned n=(uint8_t)(counter[10]+1u);counter[10]=n;if(n<=2){state[3]=0;return 1;}return ((owner[5]&64)&&state[1]==61&&(owner[3]&1))?2:0;}
void native_record_state10(uint8_t*state,uint8_t*route,uint32_t value){state[1]=0;state[0]=10;*(uint32_t*)(route+44)=value;}
