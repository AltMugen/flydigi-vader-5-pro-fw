/* Stock routing of USB OUT reports, UART setup and reply packing. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"

extern u8 output_flags, config[], uart_status, reply_pending, output_tick;
extern u32 output_since, output_time;
extern u8 output_copy[REPORT_SIZE];
extern void uart_recbuff_init(void *, u32), uart_gpio_set(u32, u32);
extern void uart_init_baudrate(u32, u32, u32, u32), uart_dma_enable(int, int);
extern void uart_mask_error_irq_enable(void);
extern u8 byte_sum(const u8 *, unsigned), uart_reply(u8, const void *);
extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
extern u8 set_test_mode(u8, u8, u8);
extern int send_other(const u8 *, u8);
extern void read_mode(u8 *, u8 *);

FN(track_output)
void track_output(const u8 *p, u32 len)
{
    u8 n = len;
    if (n < 32 || !p || p[0] != SYNC_FIRST || p[1] != SYNC_SECOND)
        return;
    if (p[2] == 0x57) {
        if (p[3] == 27) {
            output_flags |= 16;
            output_since = SYSTEM_TICK;
        }
    } else if (p[2] == 0x53 && p[3] > 4 && p[3] < 30 && p[4] == 1) {
        u8 mask, state;
        switch (p[5]) {
            case 0:
                mask = 1;
                state = 3;
                break;
            case 1:
                mask = 2;
                state = 3;
                break;
            case 2:
                mask = 3;
                state = 3;
                break;
            case 16:
                mask = 4;
                state = 2;
                break;
            case 17:
                mask = 8;
                state = 2;
                break;
            case 18:
                mask = 12;
                state = 2;
                break;
            default:
                return;
        }
        if (p[6] == state)
            output_flags |= mask;
        else
            output_flags &= ~mask;
    }
}

FN(expire_output)
void expire_output(void)
{
    if ((output_flags & 16) && SYSTEM_TICK - output_since > TICKS_MS(50))
        output_flags = 0;
}

FN(output_active)
int output_active(const u8 *p, u32 len)
{
    return output_flags != 0;
}

FN(configure_uart)
void configure_uart(void)
{
    uart_recbuff_init(&uart_in, 132);
    uart_gpio_set(64, 128);
    REG8(0x800060) |= 4;
    REG8(0x800060) &= ~4;
    uart_init_baudrate(1500000, 48000000, 0, 0);
    uart_dma_enable(1, 1);
    IRQ_MASK |= 0x10;
    DMA_RX_READY = 1;
    DMA_IRQ_MASK |= 1;
    UART_RX_TIMEOUT1 |= 64;
    uart_mask_error_irq_enable();
    IRQ_MASK |= 64;
    uart_status = 0;
    reply_pending = 0;
}

FN(remember_output)
void remember_output(const u8 *p, u8 n)
{
    if (!p[3] && !p[4])
        config[13] = 2;
    else
        config[13] = 255;
    memcpy(output_copy, p, n);
}

FN(repeat_output)
void repeat_output(void)
{
    if (output_flags) {
        if (config[13])
            config[13] = 0;
        output_tick = 0;
    } else if (SYSTEM_TICK - output_time > TICKS_MS(10)) {
        output_time = SYSTEM_TICK;
        if (config[13]) {
            if (++output_tick >= 5) {
                output_tick = 0;
                if (config[13] != 255)
                    --config[13];
                uart_reply(REPORT_SIZE, output_copy);
            }
        } else
            output_tick = 0;
    }
}

FN(report_mode)
void report_mode(const u8 *p, u8 n)
{
    u8 data[REPORT_SIZE] = {0};
    u8 a = 0, b = 0;
    u8 ok = 0;
    int mode = p[4];
    if (mode < 4u && p[5] < 64) {
        ok = 1;
        if (__builtin_expect((u8)mode <= 2, 1))
            ok = set_test_mode(mode, p[5], p[6]);
    }
    read_mode(&a, &b);
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_MODE;
    data[3] = 6;
    data[4] = ok;
    data[5] = config[CFG_MODE] == MODE_EMI;
    data[6] = a;
    data[7] = b;
    data[8] = byte_sum(data + 2, 6);
    send_other(data, REPORT_SIZE);
}

FN(report_version)
void report_version(const u8 *p, u8 n)
{
    u8 data[REPORT_SIZE] = {0};
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_VERSION;
    data[3] = 1;
    data[5] = 1;
    data[7] = RF_VERSION_LO;
    data[8] = RF_VERSION_HI;
    data[9] = byte_sum(data + 2, 7);
    send_other(data, REPORT_SIZE);
}
