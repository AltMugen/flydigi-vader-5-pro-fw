/* Scoped service front through the first post-link local-axis update.
 * Mode19 handshake and event post are explicit diagnostic boundaries. */
#include <stdint.h>
extern uint8_t stock_game[];
extern const uint8_t stock_event_channel[];
extern void stock_event_post(const void *,unsigned,unsigned,unsigned);
extern void stock_mode19_handshake(unsigned);
extern void service_prelude_native(void);
extern void local_axes_tick_native(void);
void __attribute__((noinline)) service_link_button_native(void) {
    uint8_t *g=stock_game;
    uint32_t *flags=(uint32_t *)(g+328);
    uint16_t *ticks=(uint16_t *)(g+136);
    if (!(g[290]&1u)) {
        if ((*flags&0x800000u) && *ticks>=2 && *ticks<=399 &&
            (g[440]&1u) && g[92]==19)
            stock_mode19_handshake(0);
        *flags|=0x800000u;
        *ticks=0;
        return;
    }
    ++*ticks;
    if ((*flags&0x8000u) && (*flags&128u) && !(*flags&0x10000u)) {
        *flags|=0x10000u;
        *(uint32_t *)(g+500)=3;
        stock_event_post(stock_event_channel,0x400007,0,0);
    }
    if (g[440] && g[92]==19) {
        if (*ticks==2) stock_mode19_handshake(1);
        else if (*ticks==10) stock_mode19_handshake(0);
    }
    if (*ticks>10000) *ticks=10000;
}
void service_link_front_native(void) {
    service_prelude_native();
    service_link_button_native();
    local_axes_tick_native();
}
