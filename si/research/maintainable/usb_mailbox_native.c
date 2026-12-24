/* Natural source-only USB RX mailbox and the XInput/mode11 report path.
 * The receive routine is an external synthetic input boundary in tests.
 * No USB DMA, bus or physical motor is executed.
 *
 * usb_dispatch_xinput_native is scoped to stock modes10/11 only; it is not
 * a replacement of the full 0x1e06f48 Switch/vendor dispatcher.
 */
#include <stdint.h>
extern uint8_t stock_game[];
extern const volatile uint8_t stock_rx_dma[];
extern unsigned stock_usb_receive(unsigned endpoint, void *dest,
                                  unsigned length, unsigned wait);
extern void *stock_memcpy(void *,const void *,unsigned);
extern unsigned rumble_update_native(unsigned left,unsigned right);
enum {
    RX_READY = 0, RX_INDEX = 1, MODE = 92, MODE_XINPUT = 10, MODE_11 = 11,
    MODE11_STATUS = 43, CONTROL_FLAGS = 328, MODE11_STATUS_FLAG = 0x2000,
    CURRENT_REPORT = 1436, MAILBOX_BASE = 2732, PACKET_BYTES = 64
};
static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game+off);
}
static inline void write8(unsigned off,uint8_t v) {
    *(volatile uint8_t *)(stock_game+off)=v;
}

/* Source preserves zero-byte receive behavior: a bank still becomes ready.
 * Supported fixture domain: actual 0/1 index, length0..64 as receive contract.
 * No invented validation of malformed driver output. */
unsigned usb_mailbox_receive_native(unsigned unused,unsigned endpoint) {
    (void)unused;
    unsigned n=stock_usb_receive(endpoint,0,PACKET_BYTES,0);
    uint8_t ready=read8(RX_READY);
    unsigned bank=0;
    if (!ready) write8(RX_INDEX,0);
    else bank=read8(RX_INDEX);
    volatile uint8_t *dest=stock_game+MAILBOX_BASE+bank*PACKET_BYTES;
    for(unsigned i=0;i<n;++i)dest[i]=stock_rx_dma[i];
    write8(RX_READY, (uint8_t)(ready | (bank ? 2 : 1)));
    unsigned next=bank?0:1;
    write8(RX_INDEX,(uint8_t)next);
    return next;
}

void usb_dispatch_xinput_native(void) {
    uint8_t ready=read8(RX_READY);
    if (!ready) return;
    if (ready & 1u) {
        stock_memcpy(stock_game+CURRENT_REPORT,stock_game+MAILBOX_BASE,PACKET_BYTES);
        ready=read8(RX_READY)&~1u;
    } else if (ready & 2u) {
        stock_memcpy(stock_game+CURRENT_REPORT,stock_game+MAILBOX_BASE+PACKET_BYTES,PACKET_BYTES);
        ready=read8(RX_READY)&~2u;
    } else ready=0; /* Stock may dispatch the previous current report. */
    write8(RX_READY,ready);

    unsigned mode=read8(MODE);
    volatile uint8_t *p=stock_game+CURRENT_REPORT;
    if(mode==MODE_XINPUT) {
        if(p[0]==0&&p[1]==8)(void)rumble_update_native(p[3],p[4]);
    } else if(mode==MODE_11) {
        if(p[0]==1) {
            write8(MODE11_STATUS,p[2]);
            *(volatile uint32_t *)(stock_game+CONTROL_FLAGS)|=MODE11_STATUS_FLAG;
        } else if(p[0]==2) {
            (void)rumble_update_native(p[3],p[2]);
        }
    }
}
