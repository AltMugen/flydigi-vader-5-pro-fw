#include <stdint.h>
extern uint8_t event_globals[],event_record[],game[],report_count[],report_extra[];
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern int strcmp(const char *,const char *);
/* Finite synthetic list; successful branch stops before actual IRQ unlock
 * or callback, so caller-visible marker is diagnostic only. */
unsigned native_event_choose(uint8_t *head,uint8_t *node,const char *filter){
 unsigned event=event_record[0];unsigned bypass=!(event_globals[129]&event)||event_globals[130];
 while(node!=head){uint8_t *next=*(uint8_t **)node;
  if(!node[20]&&*(uint32_t *)(node+12)&&(node[23]&event)&&(!filter||bypass||!strcmp(*(const char **)(node+16),filter))){node[21]=1;return 1;}
  node=next;
 }
 return 0;
}
/* Null callback and no removal flags only. Actual original IRQ primitives are
 * separately verified with synthetic state; no asynchronous scheduling. */
void native_timer_scan_null(void){
 local_irq_disable_native();
 for(unsigned off=16;off<=32;off+=16){uint8_t *head=event_globals+off;
  for(uint8_t *p=*(uint8_t **)head;p!=head;p=*(uint8_t **)p){
   uint32_t f=*(uint32_t *)(p+24);int32_t now=*(int32_t *)(event_globals+12),due=*(int32_t *)(p+20);
   if(!(f&0x01000000u)&&now>=due){local_irq_enable_native();local_irq_disable_native();*(uint32_t *)(p+20)=(uint32_t)now+((f>>1)&0x7fffff);}
  }
 }
 local_irq_enable_native();
}
void native_event_unique16(uint8_t *object,uint8_t *head){
 uint16_t *id=(uint16_t *)(object+28);
 for(;;){uint8_t *p=*(uint8_t **)head;while(p!=head&&*(uint16_t *)(p+28)!=*id)p=*(uint8_t **)p;if(p==head)return;*id+=1;}
}
/* Existing 44-byte RAM report cache policy; original caller computed payload. */
unsigned native_report_cache_tail(const uint8_t *state,const uint8_t *report,unsigned flag){
 if(*(uint32_t *)(state+124)){
  if(flag||!*report_extra)return 0;
  --*report_extra;return *report_extra%5==0?44:0;
 }
 uint32_t h=5381;for(unsigned i=0;i<44;++i)h=h*33+report[i];
 if(h!=*(uint32_t *)(game+568)||*report_count>=30){*(uint32_t *)(game+568)=h;game[564]=1;*report_count=0;return 44;}
 ++*report_count;if(!game[564])return 0;if(flag)return 44;game[564]=0;return 0;
}
