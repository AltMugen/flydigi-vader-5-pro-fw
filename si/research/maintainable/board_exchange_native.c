/* Natural source-only representation of SI physical-status packet.
 * GPIO and P33 input symbols are read-only fixture boundaries in tests.
 * No hardware is accessed. Volatile reads remain separate and ordered.
 */
#include <stdint.h>
extern uint8_t stock_game[], stock_config[], stock_tx_buffer[];
extern volatile uint32_t stock_gpio_a, stock_gpio_b, stock_gpio_c;
extern unsigned stock_p33_flag(unsigned channel);
extern void *stock_memcpy(void *,const void *,unsigned);
extern void *stock_memset(void *,int,unsigned);

enum {
    FRAME_BYTES = 32, EXCHANGE = 0x24, CONTROL_FLAGS = 328,
    REPLY_GATE = 276, CONNECTION_GATE = 348, LINK_STATE = 224,
    EXCHANGE_CONTROL = 92, OUTGOING_LEFT = 105, OUTGOING_RIGHT = 106
};
static inline __attribute__((always_inline))
uint32_t active_low(volatile uint32_t *port,unsigned pin,unsigned bit) {
    return (*port & (1u<<pin)) ? 0u : (1u<<bit);
}
static inline uint8_t game8(unsigned off) {
    return *(volatile uint8_t *)(stock_game+off);
}
static inline uint32_t game32(unsigned off) {
    return *(volatile uint32_t *)(stock_game+off);
}

uint8_t *board_flag_update_native(void) {
    volatile uint8_t *control=stock_config+EXCHANGE_CONTROL;
    if (game32(CONTROL_FLAGS)&0x2000u) *control=1;
    else if (*control==1) *control=0;
    return stock_config;
}
void board_frame_init_native(volatile uint8_t *frame,unsigned command) {
    if (!frame) return;
    stock_memset((void *)frame,0,FRAME_BYTES);
    frame[0]=0x5a;frame[1]=0xa5;frame[2]=(uint8_t)command;frame[3]=FRAME_BYTES;
}
unsigned board_checksum_native(const uint8_t *start) {
    unsigned sum=0;
    if(start) for(unsigned i=0;i<29;++i)sum+=*(const volatile uint8_t *)(start+i);
    return (uint8_t)sum;
}
void board_stage_reply_native(const uint8_t *frame,unsigned length) {
    if (!frame || !length) return;
    stock_memcpy(stock_tx_buffer,frame,length>FRAME_BYTES?FRAME_BYTES:length);
}
unsigned board_finish_reply_native(uint8_t *frame) {
    if (!frame) return 4;
    *(volatile uint8_t *)(frame+31)=(uint8_t)board_checksum_native(frame+2);
    if (!game32(REPLY_GATE)) return 4;
    board_stage_reply_native(frame,FRAME_BYTES);
    return 0;
}

unsigned board_exchange_native(void) {
    uint32_t buttons=0;
    buttons |= active_low(&stock_gpio_a,3,0);
    buttons |= active_low(&stock_gpio_a,1,1);
    buttons |= active_low(&stock_gpio_a,5,2);
    buttons |= active_low(&stock_gpio_a,6,3);
    buttons |= active_low(&stock_gpio_b,11,4);
    buttons |= active_low(&stock_gpio_b,6,5);
    buttons |= active_low(&stock_gpio_b,2,6);
    buttons |= active_low(&stock_gpio_b,7,7);
    buttons |= active_low(&stock_gpio_b,9,8);
    buttons |= active_low(&stock_gpio_b,1,9);
    buttons |= active_low(&stock_gpio_b,3,10);
    buttons |= active_low(&stock_gpio_b,5,11);
    if (!stock_p33_flag(1)) buttons |= 1u<<12;
    if (!stock_p33_flag(0)) buttons |= 1u<<13;
    buttons |= active_low(&stock_gpio_c,0,14);
    buttons |= active_low(&stock_gpio_c,7,15);
    buttons |= active_low(&stock_gpio_a,12,16);
    buttons |= active_low(&stock_gpio_b,4,17);
    buttons |= active_low(&stock_gpio_a,13,18);
    buttons |= active_low(&stock_gpio_a,0,19);
    buttons |= active_low(&stock_gpio_a,7,20);
    buttons |= active_low(&stock_gpio_c,6,21);
    buttons |= active_low(&stock_gpio_c,1,22);
    buttons |= active_low(&stock_gpio_b,8,23);
    buttons |= active_low(&stock_gpio_a,4,24);
    buttons |= active_low(&stock_gpio_a,2,25);

    unsigned pins=1;
    if (stock_gpio_a & (1u<<8)) pins=(stock_gpio_a&(1u<<9))?0:2;
    unsigned link=game8(CONNECTION_GATE) && !(game8(LINK_STATE)&1u)
        ? 1 : (game32(CONTROL_FLAGS)>>6)&2u;
    board_flag_update_native();
    uint8_t left=*(volatile uint8_t *)(stock_config+OUTGOING_LEFT);
    uint8_t right=*(volatile uint8_t *)(stock_config+OUTGOING_RIGHT);
    uint8_t frame[FRAME_BYTES];
    board_frame_init_native(frame,EXCHANGE);
    frame[4]=(uint8_t)((game32(CONTROL_FLAGS)&128u?0x10:0x30)|
        (*(volatile uint8_t *)(stock_config+EXCHANGE_CONTROL)&15u));
    for(unsigned i=0;i<4;++i)frame[5+i]=(uint8_t)(buttons>>(8u*i));
    frame[9]=(uint8_t)pins;
    frame[10]=(uint8_t)link;
    frame[11]=0;
    frame[12]=left;frame[13]=right;
    return board_finish_reply_native(frame);
}
