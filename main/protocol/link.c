#include "transport.h"
#include "companion.h"
#include "command.h"
#include "queue.h"
#include <string.h>

static uint8_t replied;
static uint8_t last_reply[REPORT_SIZE];

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending)
{
    if (!frame)
        return 0;
    if (priority == 1)
        queue_priority(frame);
    else
        queue_frame(frame, allow_pending != 0);
    return 1;
}

void start_companion_pairing(void)
{
    send_pairing_request();
}

void set_companion_resolution(void)
{
    send_resolution();
}

int peek_frame(uint8_t *out)
{
    return read_frame(out);
}

int poll_frame(uint8_t *out)
{
    uint8_t frame[REPORT_SIZE];
    int received = read_frame(frame);
    if (!received)
        return 0;
    if (frame[0] == 0x5a && frame[1] == 0xa5) {
        if (frame[2] == CMD_DINPUT) {
            discard_frame();
            return 0;
        }
        if (frame[2] == CMD_INPUT) {
            if (handle_companion(frame) &&
                (!replied || memcmp(frame, last_reply, sizeof frame) != 0)) {
                queue_priority(frame);
                memcpy(last_reply, frame, sizeof frame);
                replied = 1;
            }
            discard_frame();
            return 0;
        }
    }
    if (out)
        memcpy(out, frame, sizeof frame);
    discard_frame();
    return received;
}

int send_depth(uint8_t priority)
{
    return priority == 1 ? priority_depth() : tx_depth();
}

int send_capacity(uint8_t priority)
{
    int used = send_depth(priority);
    return used < QUEUE_SIZE ? QUEUE_SIZE - used : 0;
}

void link_stats(TransportStats *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof *out);
    TransportStats stats;
    transport_stats(&stats);
    out->received = stats.received;
    out->accepted = stats.accepted;
    out->bad_checksum = stats.bad_checksum;
    out->bad_size = stats.bad_size;
    out->full = stats.full;
    out->consumed = stats.consumed;
    out->queued = stats.queued;
    out->dropped = stats.dropped;
    out->priority_queued = stats.priority_queued;
    out->priority_dropped = stats.priority_dropped;
    out->sent = stats.sent;
    out->rx_depth = stats.rx_depth;
    out->tx_depth = stats.tx_depth;
    out->priority_depth = stats.priority_depth;
}
