#include <stdint.h>
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern uint8_t calibration_state[],list_state[],game[];
void native_split_clock(uint8_t *state,int32_t count){
 int32_t ticks=count/625;
 *(uint16_t *)(state+72)=(uint16_t)ticks;
 *(uint16_t *)(state+74)=(uint16_t)((count-ticks*625)|0x5000);
 *(int32_t *)(state+328)=count;
}
void native_calibration_offset(uint8_t **state){
 /* Multiplication explicitly wraps at 32 bits before signed division. */
 uint32_t scaled=(0u-*(uint16_t *)(calibration_state+16))<<20;
 *(int32_t *)(*state+304)=(int32_t)scaled/24000;
}
void native_clock_mhz(uint32_t hz){calibration_state[11]=(uint8_t)(hz/1000000);calibration_state[12]=10;}
void native_ascii_upper(uint8_t *p,unsigned n){while(n--){if(*p>='a'&&*p<='z')*p-=32;++p;}}
struct node {struct node *next,*prev;};
static inline __attribute__((always_inline)) void insert_tail(struct node *head,struct node *n){struct node *prev=head->prev;head->prev=n;n->next=head;n->prev=prev;prev->next=n;}
void native_list_global_append(struct node *n){insert_tail((struct node *)(list_state+156),n);}
void native_list_locked_append(struct node *head,struct node *n){local_irq_disable_native();insert_tail(head,n);local_irq_enable_native();}
void native_advance_report_bank(void){local_irq_disable_native();unsigned f=game[84];if(f&2){unsigned bank=f&1;game[174+bank]=0;game[84]=bank^1;game[83]++;}local_irq_enable_native();}
void native_mark_timer_node(unsigned id){local_irq_disable_native();struct node *head=(struct node *)(list_state+16);for(struct node *p=head->next;p!=head;p=p->next)if(*(uint16_t *)((uint8_t *)p+28)==id){*(uint32_t *)((uint8_t *)p+24)|=0x1000000;break;}local_irq_enable_native();}
