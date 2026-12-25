/* Natural EP0 IN packet state and DMA buffer preparation, diagnostic only.
 * Indexed CSR calls and the count register remain synthetic in tests. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_ep0_count;
extern unsigned stock_ep0_csr_read(void);
extern void stock_ep0_csr_write(unsigned);
extern void *stock_memcpy(void*,const void*,unsigned);
typedef struct {
    uint8_t address,stage;
    uint16_t remaining;
    uint8_t *base,*cursor;
    uint32_t setup_hook,out_hook;
    uint8_t state,more;
} Ep0;
_Static_assert(offsetof(Ep0,cursor)==8&&offsetof(Ep0,more)==21,"EP0 ABI");
void usb_ep0_tx_native(Ep0*c){
    if(stock_ep0_csr_read()&2)return;
    if(c->remaining){
        unsigned n=c->remaining<64?c->remaining:64;
        uint8_t **descriptor=*(uint8_t ***)(stock_game+384);
        if(descriptor){stock_memcpy(*descriptor,c->cursor,n);stock_ep0_count=n;}
        c->cursor+=n;c->remaining=(uint16_t)(c->remaining-n);
        if(c->remaining||c->more){stock_ep0_csr_write(2);return;}
    }
    stock_ep0_csr_write(10);c->stage=0;
}
