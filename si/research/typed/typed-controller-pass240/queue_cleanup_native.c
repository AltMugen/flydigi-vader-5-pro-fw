#include <stdint.h>
extern uint8_t cleanup_records[];
extern void native_quota_free(uint8_t *);
extern void local_irq_disable(void),local_irq_enable(void);
extern void native_list_join_alt(uint8_t *,uint8_t *);
static inline __attribute__((always_inline)) uint8_t *next(uint8_t *p){return *(uint8_t **)p;}
static inline __attribute__((always_inline)) uint8_t *prev(uint8_t *p){return *(uint8_t **)(p+4);}
void native_queue_cleanup(void){
 unsigned seen=0,freed=0,limit=2;
 for(unsigned i=0;i<2;++i){
  uint8_t *slot=cleanup_records+116+144*i;
  if(!*(uint32_t *)(slot+8))continue;
  local_irq_disable();
  uint8_t *head=*(uint8_t **)(*(uint8_t **)slot+256)+24;
  for(uint8_t *p=next(head);p!=head;p=next(p))++seen;
  if(seen==1)limit=1;
  for(uint8_t *p=next(head);p!=head&&freed!=(uint8_t)limit;){
   uint8_t *q=next(p);native_list_join_alt(q,prev(p));native_quota_free(p);++freed;p=q;
  }
  local_irq_enable();
 }
}
void native_queue_remove(uint8_t *record){
 local_irq_disable();
 uint8_t *head=*(uint8_t **)(record+116)+232;unsigned match=0;
 for(uint8_t *p=next(head);p!=head;){
  uint8_t *q=next(p);unsigned kind=p[10];unsigned remove=0;
  if(kind==2){match=*(uint16_t *)(p+34)==*(uint16_t *)(record+14);remove=match;}
  else if(kind==1)remove=match;
  if(remove){native_list_join_alt(q,prev(p));native_quota_free(p);}
  p=q;
 }
 head=record+32;
 for(uint8_t *p=next(head);p!=head;){
  uint8_t *q=next(p);if(p[14]==1){native_list_join_alt(q,prev(p));native_quota_free(p);}p=q;
 }
 local_irq_enable();
}
extern uint8_t dispatch_records[];
/* No actual scheduler action. Null/ineligible list is a real return path.
 * If a callback would run, return a diagnostic marker while IRQ remains held. */
unsigned native_queue_free_notify_scope(uint8_t *p){
 if(p)native_quota_free(p);
 local_irq_disable();uint8_t *h=dispatch_records;
 for(uint8_t *q=next(h);q!=h;q=next(q))
   if(*(uint32_t *)(q+228)&&!q[15]&&!*(uint32_t *)(q+276))return 1;
 local_irq_enable();return 0;
}
unsigned native_queue_transmit_scope(uint8_t *record,uint32_t *intent){
 local_irq_disable();uint8_t *head=record+32;
 for(uint8_t *p=next(head);p!=head;){
  uint8_t *q=next(p);
  if(p[11]){native_list_join_alt(q,prev(p));if(native_queue_free_notify_scope(p))return 2;p=q;continue;}
  if(!p[13]){p[13]=1;local_irq_enable();intent[0]=2;intent[1]=(uintptr_t)(p+28);intent[2]=(uint16_t)(*(uint16_t *)(p+8)+4);return 1;}
  p=q;
 }
 local_irq_enable();return 0;
}
uint8_t *native_queue_consume_scope(uint8_t *record){
 if(!record||!*(uint32_t *)(record+116))return 0;
 record[8]=1;uint8_t *head=*(uint8_t **)(record+116)+232;local_irq_disable();
 uint8_t *p=next(head);if(p==head){local_irq_enable();record[8]=0;return 0;}
 native_list_join_alt(next(p),prev(p));local_irq_enable();return p; /* before timer/dispatch */
}
unsigned native_queue_teardown_scope(uint8_t *record){
 local_irq_disable();uint8_t *head=record+32;unsigned drained=1;
 for(uint8_t *p=next(head);p!=head;){
  uint8_t *q=next(p);
  if(p[11]||p[14]==1){native_list_join_alt(q,prev(p));native_quota_free(p);}
  else if(!p[14])drained=0;
  p=q;
 }
 local_irq_enable();return drained;
}
extern void *memcpy(void *,const void *,unsigned);
/* Assembly of already allocated finite payloads, with no transport.
 * 1 = wait for further fragment, 2 = header ready, 0 = discard. */
static inline __attribute__((always_inline)) unsigned complete_fragment(uint8_t *record,uint8_t *p){
 *(uint8_t **)(record+28)=0;p[28]=record[88];p[29]=(p[10]==1?16:32)|record[89];p[30]=(uint8_t)*(uint16_t *)(p+8);p[31]=(uint8_t)(*(uint16_t *)(p+8)>>8);return 2;
}
unsigned native_queue_fragment_first(uint8_t *record,uint8_t *fragment){
 uint8_t *existing=*(uint8_t **)(record+28);
 if(existing){if(native_queue_free_notify_scope(existing))return 3;*(uint8_t **)(record+28)=0;}
 unsigned limit=((unsigned)fragment[32]|(unsigned)fragment[33]<<8)+4;
 if(*(uint16_t *)(fragment+8)<limit){*(uint8_t **)(record+28)=fragment;return 1;}
 return complete_fragment(record,fragment);
}
unsigned native_queue_fragment_next(uint8_t *record,uint8_t *fragment){
 uint8_t *existing=*(uint8_t **)(record+28);
 if(!existing){if(native_queue_free_notify_scope(fragment))return 3;return 0;}
 unsigned old=*(uint16_t *)(existing+8),added=*(uint16_t *)(fragment+8),limit=((unsigned)existing[32]|(unsigned)existing[33]<<8)+4;
 if(old+added>limit){if(native_queue_free_notify_scope(existing))return 3;*(uint8_t **)(record+28)=0;if(native_queue_free_notify_scope(fragment))return 3;return 0;}
 memcpy(existing+32+old,fragment+32,added);*(uint16_t *)(existing+8)=(uint16_t)(old+added);if(native_queue_free_notify_scope(fragment))return 3;
 if(*(uint16_t *)(existing+8)<limit)return 1;
 return complete_fragment(record,existing);
}
