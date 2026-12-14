/* Stock initialization and RF link state transitions. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "storage.h"
#include "rf_layout.h"
#include "packet.h"

extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
extern void queue_reset(Queue *);
extern Queue queue0, queue1;
extern u8 analog_read(u8);
extern void analog_write(u8, u8);
extern void usbhw_enable_manual_interrupt(u8);
extern void gpio_set_func(unsigned, unsigned), gpio_set_input_en(unsigned, unsigned);
extern void store_callback(UsbCallback), usb_callback(u8, u32, u16), init_input_state(void),
    clear_pending(void);
extern u8 tx_phase, channel_idx, link_state, link_seen, link_up, pair_flag, peer_changed,
    active_kind;
extern u8 handshake, band_mode, countdown, boost, pairing_enabled;
extern u8 channels[12] __attribute__((aligned(4))), scan_data[16] __attribute__((aligned(4)));
extern const u8 hopping[10] __attribute__((aligned(4))), scan[15] __attribute__((aligned(4)));
extern u16 tick_window, channel_misses[], link_timer;
extern volatile u16 unanswered;
extern u32 have_reply, unit_record, link_tick;
extern volatile u32 rx_wait;
extern int power_state;

FN(init_usb_irq)
void init_usb_irq(void)
{
    usbhw_enable_manual_interrupt(0xa0);
    USB_EP_ENABLE = 0xff;
}

FN(init_usb_fifo)
void init_usb_fifo(void)
{
    USB_ISO_MODE &= 0x3f;
    init_usb_irq();
    USB_MDEV &= ~8;
    USB_EP_BUFFER(1) = 0x20;
    USB_EP_BUFFER(2) = 0x40;
    USB_EP_BUFFER(3) = 0x60;
    USB_EP_BUFFER(4) = 0x80;
    USB_EP_BUFFER(5) = 0xc0;
    USB_EP_BUFFER(6) = 0xe0;
}

FN(begin_pairing)
void begin_pairing(void)
{
    pairing_enabled = 1;
    analog_write(60, 1);
}

FN(end_pairing)
void end_pairing(void)
{
    pairing_enabled = 0;
    analog_write(60, 0);
}

FN(reset_usb_queue)
void reset_usb_queue(void)
{
    queue_reset(&queue0);
}

FN(setup_usb)
void setup_usb(void)
{
    init_usb_fifo();
    store_callback(usb_callback);
    USB_EP_ENABLE = 0x7e;
    reset_usb_queue();
    gpio_set_func(4, 0);
    gpio_set_func(2, 0);
    gpio_set_input_en(6, 1);
    analog_write(11, analog_read(11) | 128);
    init_input_state();
    clear_pending();
}

FN(reset_channels)
void reset_channels(void)
{
    handshake = 0;
    band_mode = 0;
    countdown = 0;
    boost = 0;
    /* Keep aligned words and the final partial word separate for TC32 GCC. */
    memcpy(channels, hopping, 8);
    memcpy(channels + 8, hopping + 8, 2);
    memcpy(scan_data, scan, 12);
    memcpy(scan_data + 12, scan + 12, 3);
}

FN(drop_link)
void drop_link(void)
{
    channel_idx = 0;
    link_up = 0;
    tick_window = 0;
    link_seen = 0;
    reset_channels();
}

FN(save_unit)
int save_unit(void)
{
    return !append_record(UNIT_RECORD_BASE, 4, &unit_id, &unit_record);
}

FN(clear_unit)
int clear_unit(void)
{
    u8 *p = (u8 *)&unit_id;
    for (int i = 0; i < 4; i++)
        p[i] = 0;
    return !append_record(UNIT_RECORD_BASE, 4, &unit_id, &unit_record);
}

FN(retire)
void retire(void)
{
    tx_phase = TX_IDLE;
    if (have_reply) {
        if (power_state == 1)
            power_state = 0;
        else
            power_state = 2;
        unanswered = 0;
        if (link_state < LINK_PAIRED) {
            if (pair_flag) {
                pair_flag = 0;
                if (peer_changed && !save_unit())
                    unit_id.raw = 0;
                link_state = LINK_PAIRED;
                rx_wait = 550;
                link_seen = 1;
                end_pairing();
                if (!pairing_enabled) {
                    link_timer = 0;
                    link_tick = SYSTEM_TICK;
                }
            }
            queue_reset(&queue1);
        } else if (link_state == LINK_PAIRED) {
            if (active_kind)
                queue_pop(&queue1);
            link_seen = 1;
        }
        active_kind = 0;
    } else {
        ++channel_misses[channel_idx];
        if (link_state == LINK_PAIRED && tick_window)
            --tick_window;
        ++unanswered;
        (void)unanswered;
        if (unanswered > 2000 && link_seen)
            drop_link();
    }
}
