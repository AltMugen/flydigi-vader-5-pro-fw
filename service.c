/* Stock timer, USB queue and pairing setup. */
#include <string.h>
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"
#include "packet.h"

extern int reply_and_restart(u8);
extern u16 control_count, control_index;
extern u8 control_data[VENDOR_SIZE];
extern u32 vendor_tick, session_tick;
extern u8 vendor_active;
extern Queue queue0;
extern int send_vendor(const u8 *, u8);
extern u8 handshake, band_mode, boost, countdown, scan_round;
extern u16 channel_misses[], total_misses[10] __attribute__((aligned(4)));
extern void radio_init(void), setup_usb(void), configure_uart(void);
extern void gpio_set_func(unsigned, unsigned), gpio_set_input_en(unsigned, unsigned);
extern void gpio_setup_up_down_resistor(unsigned, unsigned);
extern void timer0_set_mode(int, u32, u32), timer_start(int);
extern void pm_set_suspend_power_cfg(int, int), cpu_set_gpio_wakeup(int, int, int);
extern u8 system_ready, start_state;
extern u32 system_tick;

u32 crc16(const u8 *p, int n)
{
    u16 taps[2] = {0, 0xa001};
    u32 result = 0xffff;
    for (int i = n; i > 0; --i) {
        u32 byte = *p++;
        for (int j = 0; j < 8; j++) {
            result = (result >> 1) ^ taps[(result ^ byte) & 1];
            byte >>= 1;
        }
    }
    return result;
}

extern u8 update_request(u8 *);
extern u32 defaults[];

enum { VENDOR_REPORT_ID = 5 };

typedef struct {
    u8 id, command;
    u16 length;
    u8 bytes[VENDOR_SIZE - 4];
} VendorFrame;

void handle_vendor(u8 *raw, u16 n)
{
    VendorFrame *p = (VendorFrame *)raw;
    if (n > sizeof(control_data))
        return;
    /* TC32 GCC 4.5 folds the bounds to a single comparison in this order. */
    if (n < sizeof(*p) || p->id > VENDOR_REPORT_ID || p->id < VENDOR_REPORT_ID)
        return;
    if (p->command == 1) {
        if (!p->length) {
            p->length = 8;
            memcpy(p->bytes, defaults + 1, 4);
            memcpy(p->bytes + 4, defaults, 4);
        }
    } else if (p->command == 2) {
        u8 result = update_request(raw);
        if (result)
            reply_and_restart(result);
    }
    if (!send_vendor(raw, sizeof(*p))) {
        vendor_tick = SYSTEM_TICK | 1;
        queue_push(&queue0, raw, sizeof(*p));
    }
}

void usb_callback(u8 active, u32 unused, u16 value)
{
    if (!active) {
        control_count = 0;
        control_index = 0;
    } else if (control_count < 64) {
        u16 pos = control_index;
        for (int i = 0; i < 8; i++)
            control_data[pos++] = USB_CTRL_DATA;
        control_index = pos;
        control_count += 8;
        if (control_count == VENDOR_SIZE) {
            control_index = 0;
            control_count = 0;
            handle_vendor(control_data, value);
        }
    }
}

void flush_vendor(void)
{
    if (vendor_tick && SYSTEM_TICK - vendor_tick > TICKS_US(600)) {
        u8 *item = queue_front(&queue0);
        if (!item)
            vendor_tick = 0;
        else if (send_vendor(item + 2, item[0])) {
            queue_pop(&queue0);
            vendor_tick = 0;
        }
    }
}

void service_vendor(void)
{
    if (vendor_active == 1 && SYSTEM_TICK - session_tick > TICKS_MS(120000))
        reply_and_restart(13);
    flush_vendor();
}

void score_channels(void)
{
    if (handshake == 1) {
        ++scan_round;
        for (u8 i = 0; i < CHANNEL_COUNT; i++) {
            if (i == 0 || i == 3 || i == 6)
                continue;
            total_misses[i] += channel_misses[i];
            if (scan_round >= SCORE_ROUNDS && total_misses[i] >= MISS_THRESHOLD) {
                handshake = 2;
                band_mode = i;
                countdown = 0;
                boost = (boost + 1) & 1;
                break;
            }
        }
        if (scan_round >= 2) {
            scan_round = 0;
            memset(total_misses, 0, sizeof total_misses);
        }
    } else if (handshake == 2) {
        return;
    } else if (handshake == 3) {
        if (!countdown || !--countdown)
            handshake = 1;
    } else if (handshake == 16) {
        if (!countdown || !--countdown)
            handshake = 17;
    }
}

extern void init_link(void);

void init_io(void)
{
    radio_init();
    init_link();
    timer0_set_mode(0, 0, 48000);
    timer_start(0);
    setup_usb();
    configure_uart();
    pm_set_suspend_power_cfg(2, 1);
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 1;
    system_ready = 1;
    system_tick = SYSTEM_TICK;
    start_state = 6;
    gpio_set_func(0x140, 255);
    GPIO_B_OUTPUT_ENABLE |= 64;
    gpio_set_input_en(0x140, 1);
    gpio_setup_up_down_resistor(0x140, 3);
    cpu_set_gpio_wakeup(0x101, 1, 1);
    gpio_set_input_en(0x101, 1);
    gpio_setup_up_down_resistor(0x101, 2);
}
