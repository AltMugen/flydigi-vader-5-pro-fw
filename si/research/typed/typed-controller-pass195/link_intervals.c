/* Native source-only adaptation of independently recovered link interval policy.
 * Stock valid ring: up to two mode32/128 candidate records. Software slot
 * units unchanged. No timer, radio, or hardware operation. */
#include <stdint.h>
#include <stddef.h>
typedef struct LinkNode { struct LinkNode *next,*prev; } LinkNode;
typedef struct { uint8_t kind,flags,used,sequence,quota,remaining; uint16_t mode,slot,slot_default; uint32_t reserved; LinkNode link; } LinkTask;
_Static_assert(offsetof(LinkTask,link)==16,"native list ABI");
extern LinkNode stock_link_head;
static void both_slots(LinkTask*t,uint16_t slot)
{t->slot=t->slot_default=slot;}
/* 0x1e04aa8..0x1e04c2c. Mode-dependent original time slot selection.
 * No changes to the stock durations (units are SDK slots, not ms). */
void native_link_intervals(LinkTask *t)
{
    LinkTask *candidate[2];unsigned n=0,heavy=0,others=0;
    for(LinkNode *node=stock_link_head.next;node!=&stock_link_head;node=node->next){
        LinkTask *x=(LinkTask *)((uint8_t *)node-16);
        if(x->mode==128||x->mode==32){
            if(n>=2)return;
            candidate[n++]=x;
        }
        if(x->mode==128||x->mode==64)++heavy;
        if(x->mode!=1&&x->mode!=32&&x->mode!=128)++others;
    }
    unsigned mode=t->mode;
    if(mode==128||mode==64)++heavy;
    if(!n){
        if(mode!=1)t->slot=mode==16?128:(mode==128||mode==32)?72:mode==2?26:32;
        return;
    }
    LinkTask*c=candidate[0];
    if(heavy){
        if(n!=1)return;
        if(mode==128||mode==32){
            if(c==t){
                if(t->kind==1){if(t->slot_default)t->slot=t->slot_default;}
                else if(t->kind==2)both_slots(t,350);
            }else{
                if(mode==128){both_slots(t,32);both_slots(c,64);}
                else{both_slots(c,32);both_slots(t,64);}
                c->sequence=1;
            }
        }else{
            if(mode!=1)t->slot=mode==16?128:mode==2?26:32;
            c->sequence=(uint8_t)(others+1);
            if(mode==16){c->slot=c->kind==2?128:32;c->slot_default=c->kind==2?350:32;}
            else both_slots(c,350);
        }
    }else if(n==1){
        switch(mode){
        case 1:c->sequence=(uint8_t)(others+1);break;
        case 2:t->slot=26;c->sequence=(uint8_t)(others+1);break;
        case 16:t->slot=128;c->slot=c->kind==2?128:48;c->sequence=(uint8_t)(others+1);break;
        case 64:t->slot=32;break;
        case 32:
            if(c==t){
                if(c->kind==1){if(c->slot_default)c->slot=c->slot_default;}
                else if(c->kind==2)both_slots(c,128);
            }else{
                if(c->kind==2)c->slot_default=48;
                c->slot=c->kind==2?128:48;if(c->kind!=2)c->sequence=1;t->slot=48;
            }
            break;
        default:c->slot=128;t->slot=32;c->sequence=(uint8_t)(others+1);break;
        }
    }else{
        if(t->kind==1){if(t->slot_default)t->slot=t->slot_default;}
        else if(t->kind==2){t->slot=128;t->slot_default=48;}
    }
    return;
}
