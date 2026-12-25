/* Read-only live link ring predicate and packed RAM field setter.
 * The caller supplies initialized finite lists; no scheduler or radio I/O. */
#include <stdint.h>
typedef struct LinkNode{
    struct LinkNode *next;
    uint8_t reserved[39];
    uint8_t flags;
    uint8_t rest[184];
    void *state;
} LinkNode;
extern volatile uint32_t busy_a,busy_b;
extern LinkNode links;
unsigned native_all_ready(void){
    if(busy_a||busy_b)return 0;
    unsigned count=0,ready=0;
    for(LinkNode *n=links.next;n!=&links;n=n->next){
        if(!n->state)continue;
        ++count;ready+=(n->flags>>1)&1u;
    }
    return ((uint8_t)count!=0)&&((uint8_t)count==(uint8_t)ready);
}
void native_set_signed27(void *record,int32_t value){
    uint32_t packed=(uint32_t)value&0x07ffffffu;
    if(value<0)packed|=0xf8000000u;
    volatile uint16_t *f=(volatile uint16_t *)((uint8_t*)record+48);
    f[0]=(uint16_t)packed;f[1]=(uint16_t)(packed>>16);
}
