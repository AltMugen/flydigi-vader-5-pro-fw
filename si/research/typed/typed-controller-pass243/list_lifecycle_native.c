#include <stdint.h>
struct node {struct node *next,*prev;};
extern void local_irq_disable_native(void),local_irq_enable_native(void);
static inline __attribute__((always_inline)) void remove_node(struct node *p){p->prev->next=p->next;p->next->prev=p->prev;p->next=p;p->prev=p;}
static inline __attribute__((always_inline)) void append_node(struct node *n,struct node *h){struct node *p=h->prev;h->prev=n;n->next=h;n->prev=p;p->next=n;}
void native_remove_a(struct node *p){remove_node(p);}
void native_remove_b(struct node *p){remove_node(p);}
void native_remove_c(struct node *p){remove_node(p);}
void native_append_a(struct node *n,struct node *h){append_node(n,h);}
void native_append_b(struct node *n,struct node *h){append_node(n,h);}
void native_append_c(struct node *n,struct node *h){append_node(n,h);}
void native_append_d(struct node *n,struct node *h){append_node(n,h);}
void native_set_record_flag(uint8_t *p,unsigned clear){local_irq_disable_native();p[1]=(p[1]&~2u)|(clear?0:2);local_irq_enable_native();}
extern uint8_t task_state[];
void native_set_task_pointer(void *p){local_irq_disable_native();*(void **)(task_state+416)=p;local_irq_enable_native();}
void native_finite_pool_walk(struct node *base){local_irq_disable_native();for(volatile uintptr_t *p=(volatile uintptr_t *)((uint8_t*)base+12),*h=p;(p=(volatile uintptr_t *)*p)!=h;){} for(volatile uintptr_t *p=(volatile uintptr_t *)((uint8_t*)base+4),*h=p;(p=(volatile uintptr_t *)*p)!=h;){} local_irq_enable_native();}
extern uint32_t offset_bases[];
uint32_t native_offset_convert(uint32_t x){return x-offset_bases[1]+offset_bases[0];}
