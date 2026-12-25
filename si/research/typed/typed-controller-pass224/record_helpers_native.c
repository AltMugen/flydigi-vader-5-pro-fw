#include <stdint.h>
extern uint8_t records[2][144];
void native_xor16(const uint8_t *a,const uint8_t *b,uint8_t *out){for(unsigned i=0;i<16;++i)out[i]=a[i]^b[i];}
/* Returns diagnostic marker only if the stock path would hit fatal. */
unsigned native_record_classify(uint8_t *p){
 if(!p)return 1;
 if(!((p[2]|p[110])&1)){p[196]=p[197]=0;return 0;}
 p[196]=255;
 unsigned a=p[0],b=p[108];
 if((a<=1&&b<2)||a==3||b==3){p[196]=p[197]=0;return 0;}
 if(a==2||b==2){p[196]=2;return 0;}
 if(!p[109]||!p[1])return 1;
 p[196]=1;return 0;
}
uint8_t *native_record_find(const void *p){for(unsigned i=0;i<2;++i)if(*(void **)(records[i]+116)==p)return records[i];return 0;}
void native_record_set(uint8_t *p,void *v){*(void **)(p+140)=v;}
unsigned native_record_peer_first(uint8_t *self,unsigned flag){
 for(unsigned i=0;i<2;++i){uint8_t *p=records[i];if(self==p||!*(uint16_t *)(p+88))continue;uint8_t *link=*(uint8_t **)(p+116);link[185]=flag;return 1;}
 return 0;
}
unsigned native_record_clear_pending(uint8_t *p){uint16_t *f=(uint16_t *)(p+78);if(!(*f&4096))return 0;*f&=~4096;return 1;}
