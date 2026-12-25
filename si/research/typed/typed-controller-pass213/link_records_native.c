/* Typed RAM-only link/table validators and field packing. Finite initialized
 * lists, explicit record widths; no hardware or real link operations. */
#include <stdint.h>
extern volatile unsigned char link_table[];
typedef struct Node{
    struct Node *next;
    uint8_t reserved[35];
    uint8_t flags;
    uint8_t rest[188];
    void *state;
} Node;
extern Node link_head;
extern Node task_head;
unsigned native_link_table_idle(void){
    for(unsigned i=0;i<2;++i){
        volatile unsigned char *p=link_table+i*144;
        if(p[80]&8)return 0;
        if(*(volatile uint16_t*)(p+88)&&p[4])return 0;
    }
    return 1;
}
unsigned native_link_multiple(void){
    unsigned count=0;
    for(Node *p=link_head.next;p!=&link_head;p=p->next)if(p->state&&!(p->flags&4))++count;
    return (uint8_t)count>1;
}
void native_link_pack_flags(void *ptr,unsigned enable,unsigned value){
    volatile uint16_t *p=(volatile uint16_t*)((uint8_t*)ptr+32);
    uint16_t field=(uint16_t)((enable<<15)|((value&255u)<<7));
    p[0]&=0x7f7f;p[1]&=0x7f7f;
    p[0]|=field;p[1]|=field;
}
unsigned native_mark_waiters(unsigned unused0,unsigned unused1,unsigned unused2,uint8_t *status){
    (void)unused0;(void)unused1;(void)unused2;
    if(status){status[0]=0;status[1]=0;}
    for(Node *p=task_head.next;p!=&task_head;p=p->next)if(!p->flags)p->flags=1;
    return 2;
}
