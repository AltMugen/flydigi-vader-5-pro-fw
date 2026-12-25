/* Native intrusive scheduler, valid circular list and task quotas.
 * Actual callbacks remain external; tests observe only explicit callback
 * intents and synthetic stop result, not a radio or timer operation. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct LinkNode { struct LinkNode *next,*prev; } LinkNode;
typedef struct LinkTask LinkTask;
typedef struct { void (*start)(LinkTask *); unsigned (*stop)(LinkTask *); } LinkVtable;
struct LinkTask { uint8_t kind,flags,used,sequence,quota,remaining; uint16_t mode,slot,slot_default; uint32_t reserved; LinkNode link; const LinkVtable *callbacks; };
_Static_assert(offsetof(LinkTask,link)==16,"native list ABI");
_Static_assert(offsetof(LinkTask,callbacks)==24,"native callback ABI");
extern LinkNode stock_link_head;
extern LinkTask *stock_link_current;
extern uint8_t stock_link_timer;
extern void stock_timer_reset(unsigned timer,unsigned delay);
extern void stock_timer_set(unsigned timer,void (*cb)(LinkTask *),unsigned arg,unsigned slots);
void link_schedule_native(LinkTask *forced);
void link_node_unlink_native(LinkNode *node){node->next->prev=node->prev;node->prev->next=node->next;node->next=node->prev=node;}
void link_node_append_native(LinkNode *node){LinkNode *tail=stock_link_head.prev;stock_link_head.prev=node;node->next=&stock_link_head;node->prev=tail;tail->next=node;}
bool link_switch_native(LinkTask *next){
    if(stock_link_current==next)return true;
    if(stock_link_current){unsigned delay=stock_link_current->callbacks->stop(stock_link_current);if(delay){stock_timer_reset(stock_link_timer,delay);return false;}}
    if(next)next->callbacks->start(next);stock_link_current=next;return true;
}
static LinkTask *task_for(LinkNode *node){return (LinkTask *)((uint8_t *)node-16);}
static LinkTask *choose_task(void){
    LinkTask *best=0;
    for(LinkNode *n=stock_link_head.next;n!=&stock_link_head;n=n->next){LinkTask *t=task_for(n);if((t->flags&2)||t->used>=t->sequence)continue;if(!best||best->remaining<t->remaining)best=t;}
    return best;
}
void link_schedule_native(LinkTask *forced){
    LinkTask *next=forced;
    if(!next){
        next=choose_task();
        if(!next){bool enabled=false;for(LinkNode *n=stock_link_head.next;n!=&stock_link_head;n=n->next){LinkTask*t=task_for(n);t->used=0;t->remaining=t->quota;if(!(t->flags&2))enabled=true;}
            if(enabled)next=choose_task();
            if(!next){(void)link_switch_native(0);stock_timer_reset(stock_link_timer,8);return;}
        }
    }
    if(!forced||stock_link_current!=next){
        if(!link_switch_native(next))return;
        link_node_unlink_native(&next->link);--next->remaining;++next->used;
        for(LinkNode *n=stock_link_head.next;n!=&stock_link_head;n=n->next){LinkTask *t=task_for(n);if(t->remaining<t->quota)++t->remaining;}
        link_node_append_native(&next->link);
    }
    stock_timer_set(stock_link_timer,link_schedule_native,0,next->slot);
}
