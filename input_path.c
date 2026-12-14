/* UART input dispatch and the direct USB path, stock behavior only. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"
#include "desktop.h"

extern u8 config[], reply_pending, reply_packet[REPORT_SIZE], previous_path;
extern u8 byte_sum(const u8 *, unsigned), uart_reply(u8, const void *);
extern void *memcpy(void *, const void *, unsigned);
extern u8 analog_read(u8);
extern void analog_write(u8, u8);
extern void start_reboot(void);

FN(set_analog_flag)
void set_analog_flag(int on)
{
    u8 v = analog_read(11);
    if (on)
        v |= 0x80;
    else
        v &= 0x7f;
    analog_write(11, v);
}

FN(request_reboot)
void request_reboot(void)
{
    start_reboot();
}

FN(select_direct)
void select_direct(void)
{
    desktop_active = PATH_DIRECT_USB;
    if (config[CFG_MODE] != MODE_EMI)
        config[CFG_MODE] = MODE_USB;
}

FN(update_path)
void update_path(void)
{
    if (config[CFG_MODE] == MODE_EMI)
        return;
    if (!(GPIO_B_IN & 64)) {
        if ((USB_HOST_CONNECTED & 128) && (IRQ_SOURCE & 8) && (USB_MDEV & 4)) {
            if (desktop_active != PATH_USB_IRQ) {
                desktop_active = PATH_USB_IRQ;
                config[CFG_MODE] = MODE_RADIO;
            }
        }
    } else if (desktop_active != PATH_GPIO) {
        desktop_active = PATH_GPIO;
        config[CFG_MODE] = MODE_RADIO;
    }
    if (previous_path != desktop_active) {
        if (previous_path == PATH_DIRECT_USB)
            request_reboot();
        previous_path = desktop_active;
    }
}

FN(send_reply)
void send_reply(void)
{
    if (queue_size(&reply_queue)) {
        u8 msg[REPORT_SIZE] = {0};
        u8 *first = queue_front(&reply_queue);
        if (first[0] > REPORT_SIZE)
            first[0] = REPORT_SIZE;
        memcpy(msg, first + 2, first[0]);
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        queue_pop(&reply_queue);
    } else if (reply_pending == 1) {
        reply_pending = 0;
        uart_reply(REPORT_SIZE, reply_packet);
    }
}
