#include <stdint.h>
/* Exact-original order from stock pair-load: take both links before stores. */
struct node {struct node *next,*prev;};
static inline __attribute__((always_inline)) void remove_snapshot(struct node *p){struct node n=*p;n.next->prev=n.prev;n.prev->next=n.next;p->next=p;p->prev=p;}
void native_remove_a(struct node*p){remove_snapshot(p);}
void native_remove_b(struct node*p){remove_snapshot(p);}
void native_remove_c(struct node*p){remove_snapshot(p);}
typedef struct record {struct record *next;int16_t used;uint16_t capacity;uint32_t refs;uint32_t *words;} record;
extern void native_integer_extend(record*,int);
/* Native decrement-to-minus-one loop and selection order, for established nonnegative lengths. */
record *native_integer_xor(record*a,record*b){record *larger=a;int x=b->used,y=a->used;if(y<=x)larger=b;int n=larger->used;record *smaller=y<=x?a:b;native_integer_extend(smaller,n);for(int i=n-1;i!=-1;--i)a->words[i]^=b->words[i];return a;}
