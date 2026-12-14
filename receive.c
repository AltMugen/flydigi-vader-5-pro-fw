/* Receive side of the F5 RF path. No hardware access during reconstruction. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"

typedef struct {
    u8 dma[4], len, kind, body[58];
} RxPacket;

#include "rf_layout.h"

extern u8 remote_seq, previous_seq, seq_changed, rx_seen, config[];
extern u8 report_flag, previous_report[];
extern u16 report_timer;
extern u32 count_start;
extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
extern void link_ack(u8 *);
extern u8 byte_sum(const u8 *, unsigned), uart_reply(u8, const void *);

FN(report_changed)
int report_changed(const u8 *report, u8 n)
{
    int changed = 0;
    if (n != report_flag) {
        report_flag = n;
        for (u8 i = 0; i < n; i++)
            previous_report[i] = report[i];
        changed = 1;
    } else {
        report_flag = n;
        for (u8 i = 0; i < n; i++) {
            if (report[i] != previous_report[i]) {
                previous_report[i] = report[i];
                changed = 1;
            }
        }
    }
    return changed;
}

FN(queue_command)
int queue_command(Queue *q, const u8 *p, int n)
{
    u8 msg[39];
    int send = 0;
    if (n > 37)
        return 0;
    msg[0] = n;
    msg[1] = 2;
    for (u8 i = 0; i < n; i++)
        msg[i + 2] = p[i];
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 0;
    if (q->in != q->out) {
        u8 *first = q->base + (q->out & (q->slots - 1)) * q->stride;
        /* Stock compares n bytes from the record header, not n+2. */
        for (u8 i = 0; i < (u8)n; i++) {
            if (msg[i] != first[i]) {
                send = 1;
                break;
            }
        }
    } else
        send = 1;
    if (send)
        queue_push(q, msg, n + 2);
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 1;
    return send;
}

FN(filter_axes)
void filter_axes(u16 *axis, int mode)
{
    if (!axis)
        return;
    int idx = mode;
    if ((u8)(mode - 1) > 4)
        idx = 2;
    u16 mask = axis_modes[idx].mask;
    u16 limit = axis_modes[idx].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = axis[i];
        u16 value = __builtin_abs(raw) & mask;
        axis[i] = raw > 0 ? value : -value;
        if ((s16)axis[i] >= limit)
            axis[i] = 32767;
        else if ((s16)axis[i] <= -limit)
            axis[i] = -32768;
    }
}

FN(receive_payload)
void receive_payload(u8 *frame)
{
    int len = frame[4];
    u8 n = len - 1;
    if (n > 34)
        return;
    rx_seen = 1;
    if (len > 2)
        remote_seq = frame[len + 3];
    if (previous_seq != remote_seq) {
        seq_changed = 1;
        previous_seq = remote_seq;
    }
    if (config[CFG_PACKET_COUNTS] == 1)
        ++packet_counter.received;
    if (n < 4) {
        link_ack(frame + 6);
        return;
    }
    const RxPacket *p = (const RxPacket *)frame;
    if (p->body[0] != SYNC_FIRST || p->body[1] != SYNC_SECOND)
        return;
    if (p->body[2] != 0x12 && p->body[2] != 0xfa && p->body[2] != CMD_OUTPUT) {
        if (!report_changed(frame + 6, n - 2))
            return;
        report_timer = 900;
        if (p->body[2] == CMD_CHANNEL_STATS) {
            if (p->body[4] == 1)
                config[CFG_CHANNEL_STATS] = 1;
            else if (p->body[4] == 2)
                config[CFG_CHANNEL_STATS] = 0;
            return;
        }
        /* Hints reproduce the branch layout on TC32 GCC 4.5.1. */
        if (__builtin_expect(p->body[2] == CMD_PACKET_COUNTS, 1)) {
            if (__builtin_expect(p->body[4] == 1, 0)) {
                if (!config[CFG_PACKET_COUNTS]) {
                    u8 ack[REPORT_SIZE] = {0};
                    ack[0] = SYNC_FIRST;
                    ack[1] = SYNC_SECOND;
                    ack[2] = CMD_PACKET_COUNTS;
                    ack[3] = 6;
                    ack[4] = 3;
                    if (queue_command(&command_queue, ack, REPORT_SIZE)) {
                        config[CFG_PACKET_COUNTS] = 1;
                        packet_counter.sent = 0;
                        packet_counter.received = 0;
                        count_start = SYSTEM_TICK;
                    }
                }
            } else if (p->body[4] == 2)
                config[CFG_PACKET_COUNTS] = 0;
            return;
        }
    }
    u8 msg[REPORT_SIZE] = {0};
    memcpy(msg, frame + 6, (u8)(n > 32 ? 32 : n));
    msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
    uart_reply(REPORT_SIZE, msg);
}
