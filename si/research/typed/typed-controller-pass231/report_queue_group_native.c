#include <stdint.h>
extern uint8_t game[];
extern void native_list_join(uint8_t *,uint8_t *),native_list_append(uint8_t *,uint8_t *),native_app_empty_mark(void);
extern void local_irq_disable_native(void),local_irq_enable_native(void);
static inline __attribute__((always_inline)) uint8_t *next(uint8_t *p){return *(uint8_t **)p;}
static inline __attribute__((always_inline)) uint8_t *prev(uint8_t *p){return *(uint8_t **)(p+4);}
unsigned native_report_ack_prefix(const uint8_t *state,const uint8_t *in,unsigned mode,uint8_t *out){(void)state;(void)in;(void)mode;if(!out)return 0;*(uint32_t *)(game+2036)=0;out[0]=0;*(uint32_t *)(out+4)=*(uint32_t *)(game+2032);*(uint16_t *)(out+2)=*(uint16_t *)(game+1974);return 1;}
/* Prior callback outcomes are supplied explicitly. Stop before any free;
 * otherwise return actual packed length. */
unsigned native_report_ack_tail(const uint8_t *in,int mode,uint8_t *out,uint32_t cutoff){
 uint8_t *head=game+3260;
 if(mode>=5){unsigned count=in[5];const uint32_t *id=(const uint32_t *)(in+8);const uint8_t *active=*(uint8_t **)(game+3276);for(uint8_t *p=next(head);p!=head;p=next(p)){
  if(count==255){if(*(uint16_t *)(p+34)!=*(const uint16_t *)(active+14))continue;}
  else {if(!(p[16]&1))break;if(*(uint32_t *)(p+20)!=*id)continue;}
  native_list_join(next(p),prev(p));return 256;
 }}
 uint8_t *dst=out+8;for(uint8_t *p=next(head);p!=head;p=next(p)){
  uint32_t t=*(uint32_t *)(p+24);if(cutoff&&t<=cutoff)continue;
  p[16]|=1;*(uint16_t *)dst=*(uint16_t *)(p+8);*(uint32_t *)(dst+4)=*(uint32_t *)(p+20);*(uint32_t *)(dst+8)=t;++out[0];dst+=12;
 }
 return out[0]*12u+8u;
}
unsigned native_report_ack_move(const uint8_t *request){
 uint8_t *active=*(uint8_t **)(game+3276);if(!active)return 0;
 uint32_t cutoff=*(const uint32_t *)(request+20);native_app_empty_mark();game[1970]=0;uint8_t *head=game+3260;
 for(uint8_t *p=next(head);p!=head;){
  unsigned f=p[16];if(!(f&1)||((f&2)&&(!(f&4)||*(uint16_t *)(p+18)<*(uint16_t *)(p+8)))||(cutoff&&*(uint32_t *)(p+24)>cutoff))break;
  uint8_t *q=next(p);native_list_join(q,prev(p));native_list_append(p,*(uint8_t **)(active+116)+232);if(game[3163]==1)game[3163]=2;p=q;
 }
 return 1;
}
void native_list_join_alt(uint8_t *a,uint8_t *b){*(uint8_t **)(a+4)=b;*(uint8_t **)b=a;}
unsigned native_report_remove_scope(uint8_t *record){
 local_irq_disable_native();uint8_t *head=*(uint8_t **)(record+116)+232;
 for(uint8_t *p=next(head);p!=head;p=next(p))if(p[10]==2&&*(uint16_t *)(p+34)==*(uint16_t *)(record+14)){native_list_join_alt(next(p),prev(p));return 1;}
 head=record+32;for(uint8_t *p=next(head);p!=head;p=next(p))if(p[14]==1){native_list_join_alt(next(p),prev(p));return 2;}
 local_irq_enable_native();return 0;
}
