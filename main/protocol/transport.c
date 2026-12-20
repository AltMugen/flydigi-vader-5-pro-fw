#include "transport.h"
#include "system/board.h"
#include "checksum.h"
#include "command.h"
#include "companion.h"
#include "queue.h"
#include <string.h>

static volatile uint8_t event_ready;
static volatile uint8_t link_event[2];
static TransportStats stats;

static void update_link(const uint8_t *frame)
{
    if (frame[0] != 0x5a || frame[1] != 0xa5 || frame[2] != CMD_INPUT ||
        frame[3] != INPUT_LINK_STATUS)
        return;
    link_event[0] = frame[6];
    link_event[1] = frame[7];
    event_ready = 1;
}

void receive_frame(const uint8_t *bytes, uint32_t size)
{
    ++stats.received;
    if (!bytes || size != REPORT_SIZE) {
        ++stats.bad_size;
        return;
    }
    uint8_t frame[REPORT_SIZE];
    memcpy(frame, bytes, sizeof(frame));
    if (sum_bytes(frame + 2, size - 3) != frame[size - 1]) {
        ++stats.bad_checksum;
        return;
    }

    update_link(frame);
    if (queue_push(&rx_queue, frame, sizeof(frame)) == 0)
        ++stats.accepted;
    else
        ++stats.full;
}

int read_frame(uint8_t *frame)
{
    if (!queue_count(&rx_queue))
        return 0;
    Packet *packet = queue_peek(&rx_queue);
    if (!packet)
        return 0;
    memcpy(frame, packet->data, REPORT_SIZE);
    return 1;
}

int take_link_event(uint8_t *event)
{
    if (!event || !event_ready)
        return 0;
    event[0] = link_event[0];
    event[1] = link_event[1];
    event_ready = 0;
    return 1;
}

void discard_frame(void)
{
    queue_pop(&rx_queue);
    ++stats.consumed;
}

void queue_frame(const uint8_t *frame, int allow_pending)
{
    if (!allow_pending && queue_count(&tx_queue)) {
        ++stats.dropped;
        return;
    }
    if (queue_push(&tx_queue, frame, REPORT_SIZE) == 0)
        ++stats.queued;
    else
        ++stats.dropped;
}

int tx_depth(void)
{
    return queue_count(&tx_queue);
}

void queue_priority(const uint8_t *frame)
{
    if (queue_push(&priority_queue, frame, REPORT_SIZE) == 0)
        ++stats.priority_queued;
    else
        ++stats.priority_dropped;
}

int priority_depth(void)
{
    return queue_count(&priority_queue);
}

static void send_packet(PacketQueue *queue)
{
    Packet *packet = queue_peek(queue);
    if (!packet)
        return;
    serial_write(0, packet->data, REPORT_SIZE, 0);
    ++stats.sent;
    queue_pop(queue);
}

void send_next_frame(void)
{
    if (queue_count(&priority_queue)) {
        send_packet(&priority_queue);
        return;
    }
    if (queue_count(&tx_queue))
        send_packet(&tx_queue);
}

void transport_init(void)
{
    reset_queues();
    memset(&stats, 0, sizeof(stats));
}

void transport_stats(TransportStats *out)
{
    if (!out)
        return;
    *out = stats;
    out->rx_depth = queue_count(&rx_queue);
    out->tx_depth = queue_count(&tx_queue);
    out->priority_depth = queue_count(&priority_queue);
}
