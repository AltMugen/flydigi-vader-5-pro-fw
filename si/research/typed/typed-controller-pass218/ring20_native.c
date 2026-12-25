/* Native 20-byte circular buffer operations, qualified only on initialized
 * finite RAM buffers with consistent pointer/count state. The local IRQ
 * functions are separately verified architecture primitives in the harness. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern void *memset(void *,int,unsigned);
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern uint8_t ring_read_scratch[20];
typedef struct {
    uint8_t *start,*end,*read,*write,*cached_write;
    unsigned cached_count,count,capacity;
} Ring;
unsigned native_ring_write20(Ring *r,const uint8_t *src){
    if(!r)return 0;local_irq_disable_native();
    if(r->capacity-r->count<20){local_irq_enable_native();return 0;}
    unsigned tail=(unsigned)(r->end-r->write);if(tail<20){memcpy(r->write,src,tail);memcpy(r->start,src+tail,20-tail);r->write=r->start+20-tail;}
    else{memcpy(r->write,src,20);r->write+=20;}
    r->count+=20;r->cached_write=r->write;r->cached_count=r->count;local_irq_enable_native();return 20;
}
unsigned native_ring_read20(Ring *r){
    if(!r)return 0;if(r->read>=r->end)r->read=r->start;
    if(r->count<20){memset(ring_read_scratch,0,20);return 0;}
    unsigned tail=(unsigned)(r->end-r->read);if(tail>20)tail=20;
    memcpy(ring_read_scratch,r->read,tail);uint8_t *next=r->read+tail;
    if(tail<20){memcpy(ring_read_scratch+tail,r->start,20-tail);next=r->start+20-tail;}
    local_irq_disable_native();r->count-=20;r->cached_count-=20;r->read=next;local_irq_enable_native();return 20;
}
/* Finite linked record lists only, no concurrent mutation in fixtures. */
static inline __attribute__((always_inline)) uint16_t le16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
unsigned native_link_queued_bytes(const uint8_t *record){
    unsigned n=0;local_irq_disable_native();
    if(!(record[80]&8)&&record[6]){
        uint8_t *owner=*(uint8_t *const*)(record+116);uint8_t *head=owner+232;
        for(uint8_t *p=*(uint8_t**)head;p!=head;p=*(uint8_t**)p)if(p[10]==2&&le16(p+34)==le16(record+14))n+=le16(p+32);
        head=(uint8_t*)record+32;
        for(uint8_t *p=*(uint8_t**)head;p!=head;p=*(uint8_t**)p)if(p[14]==1)n+=(unsigned)le16(p+8)-4;
    }
    local_irq_enable_native();return n;
}
