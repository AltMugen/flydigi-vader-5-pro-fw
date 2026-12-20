#include "transport.h"
#include "driver/board.h"
#include "checksum.h"
#include "command.h"
#include "companion.h"
#include "queue.h"
#include "system/device.h"
#include "system/settings.h"
#include <string.h>

static Packet tx_buffer[QUEUE_SIZE];
static Packet priority_buffer[QUEUE_SIZE];
static Packet rx_buffer[QUEUE_SIZE];

PacketQueue tx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)tx_buffer};
PacketQueue priority_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)priority_buffer};
PacketQueue rx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)rx_buffer};

static void reset_queues(void)
{
    tx_queue.write = tx_queue.read = 0;
    priority_queue.write = priority_queue.read = 0;
    rx_queue.write = rx_queue.read = 0;
}

static volatile uint8_t event_ready;
static volatile uint8_t link_event[2];
static TransportStats stats;

/* The last frame answered through the priority queue, to answer a repeat once. */
static uint8_t replied;
static uint8_t last_reply[REPORT_SIZE];

FrameKind classify_frame(const uint8_t *frame)
{
    if (!has_sync(frame))
        return FRAME_UNFRAMED;
    switch (frame[2]) {
        case CMD_INPUT:
            return FRAME_COMPANION;
        case CMD_DINPUT:
            return FRAME_DINPUT;
        case CMD_XINPUT_RUMBLE:
            return FRAME_RUMBLE;
        case CMD_IGNORED:
            return FRAME_IGNORED;
        default:
            return FRAME_COMMAND;
    }
}

static void update_link(const uint8_t *frame)
{
    if (classify_frame(frame) != FRAME_COMPANION || frame[3] != INPUT_LINK_STATUS)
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

int peek_frame(uint8_t *frame)
{
    if (!queue_count(&rx_queue))
        return 0;
    Packet *packet = queue_peek(&rx_queue);
    if (!packet)
        return 0;
    memcpy(frame, packet->data, REPORT_SIZE);
    return 1;
}

static int take_link_event(uint8_t *event)
{
    if (!event || !event_ready)
        return 0;
    event[0] = link_event[0];
    event[1] = link_event[1];
    event_ready = 0;
    return 1;
}

static void discard_frame(void)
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

void queue_priority(const uint8_t *frame)
{
    if (queue_push(&priority_queue, frame, REPORT_SIZE) == 0)
        ++stats.priority_queued;
    else
        ++stats.priority_dropped;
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

static void send_next_frame(void)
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

int poll_frame(uint8_t *out)
{
    uint8_t frame[REPORT_SIZE];
    int received = peek_frame(frame);
    if (!received)
        return 0;
    FrameKind kind = classify_frame(frame);
    if (kind == FRAME_DINPUT) {
        discard_frame();
        return 0;
    }
    if (kind == FRAME_COMPANION) {
        if (handle_companion(frame) && (!replied || memcmp(frame, last_reply, sizeof frame) != 0)) {
            queue_priority(frame);
            memcpy(last_reply, frame, sizeof frame);
            replied = 1;
        }
        discard_frame();
        return 0;
    }
    if (out)
        memcpy(out, frame, sizeof frame);
    discard_frame();
    return received;
}

int send_depth(uint8_t priority)
{
    return queue_count(priority == 1 ? &priority_queue : &tx_queue);
}

int send_capacity(uint8_t priority)
{
    int used = send_depth(priority);
    return used < QUEUE_SIZE ? QUEUE_SIZE - used : 0;
}

void route_wired(void)
{
    set_usb_route(1);
}

void route_wireless(void)
{
    set_usb_route(0);
}

static void update_radio_version(void)
{
    uint8_t version[2];
    if (!take_link_event(version))
        return;

    set_radio_version(version);
}

void reports_update(void)
{
    update_radio_version();
    send_next_frame();
}
