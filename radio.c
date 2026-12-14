/* Vader 5 Pro RF 1.0.4.8, stock code. All names inferred.
 * MMIO widths and the order of volatile accesses matter. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"

extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
extern void rf_set_tx_rx_off(void);
extern void rf_set_channel(s8 channel, u16 mode);
extern u8 uart_is_parity_error(void);
extern void uart_clear_parity_error(void);
extern u8 uart_send_dma(void *data);
extern void other_timer(void);
extern int parse_input(void);

extern u8 config[], channel_idx, tx_phase, ready, sending_ef, last_ef;
extern u8 link_state, link_up, link_flag, link_wait, report_flag;
extern s8 channels[];
extern volatile u16 timeout_count;
extern u16 tick_window, report_timer;
extern u32 have_reply;
extern volatile u32 rx_wait;
extern void *volatile tx_ptr;
extern int power_state;

FN(radio_power)
void radio_power(void)
{
    if (power_state > 1) {
        REG8(0x800f04) = 70;
        REG8(0x801229) |= 2;
        REG8(0x800f0c) = 54;
        REG8(0x801229) |= 1;
    } else {
        REG8(0x800f04) = 112;
        REG8(0x801229) &= ~2;
        REG8(0x800f0c) = 84;
        REG8(0x801229) &= ~1;
    }
}

FN(next_channel)
u8 next_channel(u8 unused, u8 channel)
{
    (void)unused;
    return (channel + 1) % CHANNEL_COUNT;
}

FN(send_frame)
void send_frame(void *src, u32 unused)
{
    (void)unused;
    radio_power();
    rf_set_channel(channels[channel_idx], 0);
    RF_START_TICK = SYSTEM_TICK;
    RF_LL_CTRL3 |= 4;
    REG8(0x800f00) = 0x85;
    DMA3_ADDRESS = (u16)(u32)src;
}

FN(dispatch)
void dispatch(void)
{
    if (ready == 1) {
        if (config[CFG_PACKET_COUNTS]) {
            if (config[CFG_PACKET_COUNTS] == 1)
                ++packet_counter.sent;
            else if (config[CFG_PACKET_COUNTS] == 3) {
                config[CFG_PACKET_COUNTS] = 1;
                ++packet_counter.sent;
            }
        }
        tx_phase = TX_SENDING;
        rf_set_tx_rx_off();
        have_reply = 0;
        u32 wait = rx_wait;
        send_frame(tx_ptr, wait);
        RF_IRQ_STATUS = 0xffff;
        ready = 0;
        if (sending_ef == 1) {
            sending_ef = 0;
            last_ef = 1;
        } else
            last_ef = 0;
    }
}

FN(tx_timer)
void tx_timer(void)
{
    link_flag = 0;
    if (!link_up)
        link_wait = 1;
    else if (link_state == LINK_PAIRED && tick_window)
        channel_idx = next_channel(0, channel_idx);
    dispatch();
}

FN(radio_irq)
void radio_irq(void)
{
    u16 status = RF_IRQ_STATUS;
    if (!status)
        return;
    if (status & RF_IRQ_TX) {
        u32 now, wait;
        tx_phase = TX_WAIT_REPLY;
        RF_IRQ_STATUS = RF_IRQ_TX;
        now = SYSTEM_TICK;
        wait = rx_wait;
        REG8(0x800f00) = 0x80;
        RF_WAIT_TICKS = wait - 1;
        RF_START_TICK = now;
        RF_LL_CTRL3 |= 4;
        REG16(0x800f00) = 0x3f86;
    }
    if (status & RF_IRQ_RX) {
        tx_phase = TX_RECEIVED;
        RF_IRQ_STATUS = RF_IRQ_RX;
    }
    if (status & RF_IRQ_TIMEOUT) {
        ++timeout_count;
        tx_phase = TX_TIMEOUT;
        RF_IRQ_STATUS = RF_IRQ_TIMEOUT;
    }
}

FN(uart_reply)
u8 uart_reply(u8 size, const void *data)
{
    uart_out.n = size;
    memcpy(uart_out.payload, data, size);
    return uart_send_dma(&uart_out);
}

FN(uart_irq)
void uart_irq(void)
{
    if (UART_STATUS1 & 1)
        UART_STATE = 0x80;
    if (DMA_RX_READY & 1) {
        parse_input();
        memset(uart_in.payload, 0, uart_in.n);
        uart_in.n = 0;
        DMA_RX_READY = 1;
    }
    if (uart_is_parity_error())
        uart_clear_parity_error();
}

FN(decay)
void decay(void)
{
    if (report_timer && --report_timer == 0)
        report_flag = 0;
}

FN(irq_handler)
void irq_handler(void)
{
    uart_irq();
    if (IRQ_SOURCE & 1) {
        if (config[CFG_MODE] == MODE_RADIO) {
            decay();
            tx_timer();
        } else if (!config[CFG_MODE])
            other_timer();
        TIMER_STATUS = 1;
    }
    if (config[CFG_MODE] == MODE_RADIO)
        radio_irq();
    IRQ_SOURCE = ~0u;
}

FN(store_callback)
void store_callback(UsbCallback value)
{
    callback_slot = value;
}

FN(crc32_half_cal)
u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n)
{
    for (int j = 0; j < n; ++j)
        state = (state >> 4) ^ lookup[(state ^ p[j]) & 15];
    return state;
}
