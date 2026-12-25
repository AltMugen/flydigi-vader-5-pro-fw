#include <stdint.h>
struct node {struct node *next,*prev;};
/* Snapshot the known aligned two-word links together before modifying either. */
static inline __attribute__((always_inline)) void remove_snapshot(struct node *p){uint64_t pair=*(uint64_t*)p;struct node *next=(struct node*)(uintptr_t)pair,*prev=(struct node*)(uintptr_t)(pair>>32);next->prev=prev;prev->next=next;p->next=p;p->prev=p;}
void native_remove_a(struct node*p){remove_snapshot(p);}
void native_remove_b(struct node*p){remove_snapshot(p);}
void native_remove_c(struct node*p){remove_snapshot(p);}
