#include "protocol/transport.h"
#include "base/wire.h"
#include "driver/irq.h"
#include "driver/power_pins.h"
#include "protocol/board_port.h"
#include "protocol/checksum.h"
#include "protocol/command.h"
#include "protocol/companion.h"
#include "protocol/queue.h"
#include "system/device.h"
#include <stdbool.h>
#include <string.h>

static Packet tx_buffer[QUEUE_SIZE];
static Packet priority_buffer[QUEUE_SIZE];
static Packet rx_buffer[QUEUE_SIZE];

/* Frames from the radio chip, pushed by receive_frame(), and the two queues
 * of frames for it, of which transport_update() sends one frame per call. The
 * driver copies that frame, so its slot is free again at once.
 * receive_frame() runs in the serial interrupt and the loop pops rx_queue:
 * the interrupt fills only a free slot, and the loop frees a slot only after
 * it has copied the frame out. */
static PacketQueue tx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)tx_buffer};
static PacketQueue priority_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)priority_buffer};
static PacketQueue rx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)rx_buffer};

static struct {
    /* The radio version of the last link status report that receive_frame()
     * saw and transport_update() has not stored yet. receive_frame() runs in
     * the serial interrupt and replaces the version whether it was taken or
     * not; take_link_event() reads and clears it with interrupts masked. */
    volatile bool event_ready;
    uint8_t link_event[2];
    /* Counted here and read through transport_stats(). receive_frame() counts
     * what arrives, the loop what it sends and consumes. */
    TransportStats stats;
    /* The last frame answered through the priority queue, to answer a repeat
     * once. */
    bool replied;
    uint8_t last_reply[REPORT_SIZE];
} transport;

static void reset_queues(void)
{
    tx_queue.write = tx_queue.read = 0;
    priority_queue.write = priority_queue.read = 0;
    rx_queue.write = rx_queue.read = 0;
}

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
    const InputFrame *status = (const InputFrame *)frame;
    if (classify_frame(frame) != FRAME_COMPANION || status->type != INPUT_LINK_STATUS)
        return;
    transport.link_event[0] = status->link.version[0];
    transport.link_event[1] = status->link.version[1];
    irq_barrier();
    transport.event_ready = true;
}

void receive_frame(const uint8_t *bytes, uint32_t size)
{
    ++transport.stats.received;
    if (!bytes || size != REPORT_SIZE) {
        ++transport.stats.bad_size;
        return;
    }
    uint8_t frame[REPORT_SIZE];
    memcpy(frame, bytes, sizeof(frame));
    if (sum_bytes(frame + 2, size - 3) != frame[size - 1]) {
        ++transport.stats.bad_checksum;
        return;
    }

    update_link(frame);
    if (queue_push(&rx_queue, frame, sizeof(frame)) == QUEUE_OK)
        ++transport.stats.accepted;
    else
        ++transport.stats.full;
}

bool peek_frame(uint8_t *frame)
{
    if (!queue_count(&rx_queue))
        return false;
    Packet *packet = queue_peek(&rx_queue);
    if (!packet)
        return false;
    memcpy(frame, packet->data, REPORT_SIZE);
    return true;
}

static bool take_link_event(uint8_t *event)
{
    if (!event)
        return false;
    /* A report that arrived between the two bytes would leave half of each
     * version, and one that arrived before the flag is cleared would be lost. */
    uint32_t mask = irq_mask();
    bool ready = transport.event_ready;
    if (ready) {
        event[0] = transport.link_event[0];
        event[1] = transport.link_event[1];
        transport.event_ready = false;
    }
    irq_unmask(mask);
    return ready;
}

static void discard_frame(void)
{
    queue_pop(&rx_queue);
    ++transport.stats.consumed;
}

void send_reply(const uint8_t *frame)
{
    if (queue_push(&tx_queue, frame, REPORT_SIZE) == QUEUE_OK)
        ++transport.stats.queued;
    else
        ++transport.stats.dropped;
}

void send_report(const uint8_t *frame)
{
    if (queue_count(&tx_queue)) {
        ++transport.stats.dropped;
        return;
    }
    send_reply(frame);
}

void send_priority(const uint8_t *frame)
{
    if (queue_push(&priority_queue, frame, REPORT_SIZE) == QUEUE_OK)
        ++transport.stats.priority_queued;
    else
        ++transport.stats.priority_dropped;
}

static void send_packet(PacketQueue *queue)
{
    Packet *packet = queue_peek(queue);
    if (!packet)
        return;
    serial_write(0, packet->data, REPORT_SIZE, 0);
    ++transport.stats.sent;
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
    /* The serial interrupt may already be pushing frames. */
    uint32_t mask = irq_mask();
    reset_queues();
    memset(&transport.stats, 0, sizeof(transport.stats));
    irq_unmask(mask);
}

void transport_stats(TransportStats *out)
{
    if (!out)
        return;
    /* With interrupts masked, the counters of the frames received add up. */
    uint32_t mask = irq_mask();
    *out = transport.stats;
    out->rx_depth = queue_count(&rx_queue);
    irq_unmask(mask);
    out->tx_depth = queue_count(&tx_queue);
    out->priority_depth = queue_count(&priority_queue);
}

/* Takes the next received frame off the queue. A frame the radio chip sent on
 * its own account is answered or dropped here; any other is copied to out, if
 * there is one, and the result is true. */
bool poll_frame(uint8_t *out)
{
    uint8_t frame[REPORT_SIZE];
    if (!peek_frame(frame))
        return false;
    FrameKind kind = classify_frame(frame);
    if (kind == FRAME_DINPUT) {
        discard_frame();
        return false;
    }
    if (kind == FRAME_COMPANION) {
        if (handle_companion(frame) &&
            (!transport.replied || memcmp(frame, transport.last_reply, sizeof frame) != 0)) {
            send_priority(frame);
            memcpy(transport.last_reply, frame, sizeof frame);
            transport.replied = true;
        }
        discard_frame();
        return false;
    }
    if (out)
        memcpy(out, frame, sizeof frame);
    discard_frame();
    return true;
}

int send_depth(bool priority)
{
    return queue_count(priority ? &priority_queue : &tx_queue);
}

int send_capacity(bool priority)
{
    int used = send_depth(priority);
    return used < QUEUE_SIZE ? QUEUE_SIZE - used : 0;
}

void route_wired(void)
{
    set_usb_route(true);
}

void route_wireless(void)
{
    set_usb_route(false);
}

static void update_radio_version(void)
{
    uint8_t version[2];
    if (!take_link_event(version))
        return;

    set_radio_version(version);
}

void transport_update(void)
{
    update_radio_version();
    send_next_frame();
}
