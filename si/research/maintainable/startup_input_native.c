/* Periodic Main input mapping and startup strap debounce.
 * The GPIO symbol is a read-only synthetic input in diagnostic tests.
 * No ADC, USB, reset or physical event execution. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern volatile uint8_t stock_strap_counter;
extern volatile uint32_t stock_gpio_a;
extern const uint8_t stock_event_channel[];
extern unsigned companion_lt(void),companion_rt(void);
extern void stock_event_post(const void *,unsigned,unsigned,unsigned);
unsigned __attribute__((noinline)) main_buttons_native(void) {
    const volatile uint8_t *raw=stock_game+949;
    unsigned b=raw[1],a=raw[0],c=raw[2],d=raw[3];
    return a|(b<<8)|(c<<16)|(d<<24);
}
unsigned __attribute__((noinline)) startup_gate_native(void) {return 1;}
unsigned __attribute__((noinline)) strap_debounce_native(void) {
    if (stock_gpio_a&(1u<<15)) {stock_strap_counter=0;return 0;}
    unsigned count=stock_strap_counter;
    if (count<=16) {stock_strap_counter=(uint8_t)(count+1);return 0;}
    stock_strap_counter=0;return 1;
}
static inline uint32_t move_bit(uint32_t value,unsigned from,unsigned to) {
    return ((value>>from)&1u)<<to;
}
void startup_input_native(void) {
    uint8_t *g=stock_game;
    g[12]=g[13]=0;
    uint32_t raw=main_buttons_native(),buttons=0;
    buttons=move_bit(raw,0,15)|move_bit(raw,1,14)|move_bit(raw,2,13)|move_bit(raw,3,12)|
            move_bit(raw,4,2)|move_bit(raw,5,1)|move_bit(raw,6,8)|move_bit(raw,7,3)|
            move_bit(raw,8,0)|move_bit(raw,9,9)|move_bit(raw,10,4)|move_bit(raw,11,5)|
            move_bit(raw,12,6)|move_bit(raw,13,7)|move_bit(raw,14,10)|move_bit(raw,15,11)|
            move_bit(raw,24,17)|move_bit(raw,27,16);
    *(uint32_t *)(g+288)=buttons;
    g[12]=(uint8_t)companion_lt();g[13]=(uint8_t)companion_rt();
    if (!startup_gate_native()) {
        *(uint32_t *)(g+288)|=0x10000;
        *(uint32_t *)(g+328)|=1;
    }
    if (!strap_debounce_native()) return;
    *(uint32_t *)(stock_config+96)=1;
    *(uint16_t *)(g+152)=80;
    *(uint32_t *)(g+500)=7;
    stock_event_post(stock_event_channel,0x40000a,0,0);
}
