/* Scoped EP0 software routing after the architectural IRQ prologue.
 * Setup packets and registered OUT callbacks are intentionally unqualified.
 * Only bounded synthetic register/packet fixtures, no physical USB. */
#include <stdint.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_usb_port[];
extern void stock_usb_address_write(unsigned),stock_ep0_csr_write(unsigned);
extern unsigned stock_ep0_csr_read(void);
extern void usb_ep0_tx_native(void*);
extern _Noreturn void scope_unqualified(void);
typedef struct {
    uint8_t address,stage;
    uint16_t remaining;
    uint8_t *base,*cursor;
    void *setup_hook,*out_hook;
    uint8_t state,more,flags,reserved;
} Ep0;
static inline __attribute__((always_inline)) void stage4_receive(Ep0*c) {
    c->stage=0;
    stock_usb_address_write(0);
    stock_usb_port[0]&=~0x900u;
}
void usb_ep0_idle_route_native(void) {
    uint8_t *allocation=*(uint8_t **)(stock_game+412);
    if(!allocation)return;
    Ep0*c=(Ep0*)(allocation+512);
    if(c->flags&2) {
        c->state=3;
        stock_usb_address_write(c->address);
        c->flags&=(uint8_t)~2u;
    }
    unsigned csr=stock_ep0_csr_read();
    if(csr&4) {
        stock_ep0_csr_write(0);
        if(c->stage!=4)c->stage=0;
        return;
    }
    if(csr&16) {
        stock_ep0_csr_write(128);
        if(c->stage==4){if(csr&1)stage4_receive(c);return;}
        c->stage=0;
    }
    switch(c->stage) {
    case 0:if(csr&1)scope_unqualified();return;
    case 1:usb_ep0_tx_native(c);return;
    case 2:
        if(!(csr&1))return;
        if(c->out_hook)scope_unqualified();
        c->stage=0;stock_ep0_csr_write(72);return;
    case 4:if(csr&1)stage4_receive(c);return;
    default:return;
    }
}
