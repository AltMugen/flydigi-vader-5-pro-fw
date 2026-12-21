#include "protocol/dock_serial.h"
#include "base/wire.h"
#include "driver/dock_uart.h"
#include "driver/irq.h"
#include "protocol/board_port.h"
#include "protocol/checksum.h"
#include "protocol/dock.h"
#include <stddef.h>
#include <string.h>

/* A frame in either direction. After the payload comes the sum of the bytes
 * that length counts. */
typedef struct {
    uint8_t sync[2];
    uint8_t command; /* DockCommand */
    uint8_t length;  /* the payload's, and two more for this byte and the command */
    uint8_t payload[];
} DockFrame;

_Static_assert(sizeof(DockFrame) == 4, "dock frame header");

enum {
    COUNTED_HEADER = 2, /* the command and the length byte */
    UNCOUNTED = 3,      /* the sync bytes and the sum */
    SHORTEST_FRAME = 5  /* one without a payload */
};

/* length is the frame's length byte. */
static uint8_t frame_sum(const uint8_t *frame, uint8_t length)
{
    return sum_bytes(frame + offsetof(DockFrame, command), length);
}

/* The dock line runs at 115200 bit/s, so even the shortest frame takes about
 * half a millisecond, and the loop handles a frame on its next pass. A frame
 * that arrives before that is dropped and counted as busy, as the factory
 * image does. */
static struct {
    /* The last frame that passed the checks, and its length. */
    uint8_t frame[64];
    uint8_t size;
    /* Set by the receive callback, in the UART interrupt, once frame holds one
     * to handle; cleared by process_dock_frame() once it has handled it. The
     * callback leaves frame alone while this is set. */
    volatile bool pending;
    /* The callback counts what arrives, the loop what it sends and handles. */
    DockStats stats;
} serial;

/* Called by the interrupt of the dock's UART. data stays as it is until the
 * next frame. */
static void receive_dock_frame(const uint8_t *data, uint32_t length)
{
    ++serial.stats.received;
    if (serial.pending) {
        ++serial.stats.busy;
        return;
    }
    if (!data || length < SHORTEST_FRAME || length > sizeof serial.frame) {
        ++serial.stats.bad_length;
        return;
    }
    const DockFrame *frame = (const DockFrame *)data;
    if (length != (uint32_t)frame->length + UNCOUNTED) {
        ++serial.stats.bad_length;
        return;
    }
    if (data[length - 1] != frame_sum(data, frame->length)) {
        ++serial.stats.bad_checksum;
        return;
    }
    memcpy(serial.frame, data, length);
    serial.size = length;
    ++serial.stats.accepted;
    serial.stats.last_received = frame->command;
    irq_barrier();
    serial.pending = true;
}

void dock_serial_init(void)
{
    serial.size = 0;
    serial.pending = false;
    memset(&serial.stats, 0, sizeof serial.stats);
    uart1_set_callback(receive_dock_frame);
}

void send_dock_frame(DockCommand command, const uint8_t *data, uint8_t length)
{
    uint8_t message[64];
    DockFrame *frame = (DockFrame *)message;
    start_frame(message, command);
    frame->length = length + COUNTED_HEADER;
    memcpy(message + sizeof *frame, data, length);
    message[sizeof *frame + length] = frame_sum(message, length + COUNTED_HEADER);
    ++serial.stats.sent;
    serial.stats.last_sent = command;
    serial_write_half_duplex(message, frame->length + UNCOUNTED, 0);
}

void process_dock_frame(void)
{
    if (!serial.pending)
        return;
    irq_barrier();
    const DockFrame *frame = (const DockFrame *)serial.frame;
    uint8_t length = frame->length < COUNTED_HEADER ? 0 : frame->length - COUNTED_HEADER;
    ++serial.stats.handled;
    switch (frame->command) {
        case DOCK_STATUS:
            ++serial.stats.status;
            handle_dock_status(frame->payload, length);
            break;
        case DOCK_COLORS:
            ++serial.stats.colors;
            handle_dock_colors(frame->payload, length);
            break;
        default:
            ++serial.stats.unknown;
            break;
    }
    irq_barrier();
    serial.pending = false;
}

void dock_stats(DockStats *out)
{
    if (!out)
        return;
    /* With interrupts masked, the counters of the frames received add up. */
    uint32_t mask = irq_mask();
    *out = serial.stats;
    out->pending = serial.pending;
    out->size = serial.size;
    irq_unmask(mask);
}
