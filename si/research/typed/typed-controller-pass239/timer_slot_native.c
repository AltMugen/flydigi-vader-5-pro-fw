#include <stdint.h>
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern void native_event_unique16(uint8_t *,uint8_t *);
extern uint8_t timer_slots[],timer_globals[],game[];
static inline __attribute__((always_inline)) uint8_t *claim(void){
 local_irq_disable_native();
 for(unsigned i=0;i<2;++i){uint8_t *p=timer_slots+32*i;if(!p[31]){p[31]=1;local_irq_enable_native();return p;}}
 local_irq_enable_native();return 0;
}
static inline __attribute__((always_inline)) uint8_t *prepare(uint32_t callback,uint32_t data,unsigned interval,unsigned flag,unsigned half_ticks){
 uint8_t *p=claim();if(!p)return 0; /* stop before real allocation */
 *(uint32_t *)(p+12)=callback;*(uint32_t *)(p+8)=data;p[30]=0;
 *(uint32_t *)(p+24)=(*(uint32_t *)(p+24)&0xfc000000)|(interval&0xffffff)|((flag&1)<<25);
 *(uint32_t *)(p+20)=*(uint32_t *)(timer_globals+(half_ticks?12:8))+(half_ticks?interval>>1:interval/10);
 return p; /* explicit stop before unknown name callback */
}
uint8_t *native_timer_10_scope(uint32_t callback,uint32_t data,unsigned interval){return prepare(callback,data,interval<=3?3:interval,1,0);}
uint8_t *native_timer_half_scope(uint32_t callback,uint32_t data,unsigned interval,unsigned flag){return prepare(callback,data,interval,flag,1);}
static inline __attribute__((always_inline)) void finish_id(uint8_t *p,uint32_t prior,uint32_t data){
 *(uint32_t *)(p+16)=prior?prior:31541391u;
 uint16_t *seq=(uint16_t *)(game+172);*seq+=1;*(uint16_t *)(p+28)=*seq?*seq:(uint16_t)data;
}
void native_timer_append_link(uint8_t *node,uint8_t *head){uint8_t *prev=*(uint8_t **)(head+4);*(uint8_t **)(head+4)=node;*(uint8_t **)node=head;*(uint8_t **)(node+4)=prev;*(uint8_t **)prev=node;}
unsigned native_timer_10_tail(uint8_t *p,uint32_t prior,uint32_t data){
 finish_id(p,prior,data);local_irq_disable_native();native_event_unique16(p,timer_globals+24);unsigned id=*(uint16_t *)(p+28);native_timer_append_link(p,timer_globals+24);local_irq_enable_native();return id; /* stop before scheduler callback */
}
uint8_t *native_timer_half_tail(uint8_t *p,uint32_t prior,uint32_t data){finish_id(p,prior,data);return p;}
void native_timer_set_data(unsigned id,uint32_t value){
 uint8_t *h=timer_globals+24;local_irq_disable_native();for(uint8_t *p=*(uint8_t **)h;p!=h;p=*(uint8_t **)p)if(*(uint16_t *)(p+28)==id)*(uint32_t *)(p+12)=value;local_irq_enable_native();
}
void native_timer_mark_other(unsigned id){
 uint8_t *h=timer_globals+32;local_irq_disable_native();for(uint8_t *p=*(uint8_t **)h;p!=h;p=*(uint8_t **)p)if(*(uint16_t *)(p+28)==id){*(uint32_t *)(p+24)|=0x1000000;break;}local_irq_enable_native();
}
