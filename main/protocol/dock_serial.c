#include "protocol/dock_serial.h"
#include "driver/dock_uart.h"
#include "protocol/board_port.h"
#include "protocol/checksum.h"
#include "protocol/command.h"
#include "protocol/dock.h"
#include <string.h>

static struct {
    /* The last frame that passed the checks, and its length. */
    uint8_t frame[64];
    uint8_t size;
    /* Set by the receive callback when frame holds one to handle, cleared by
     * process_dock_frame(). Frames that arrive in between are dropped. */
    volatile bool pending;
    DockStats stats;
} serial;

static void receive_dock_frame(const uint8_t *data, uint32_t length)
{
    ++serial.stats.received;
    if (serial.pending) {
        ++serial.stats.busy;
        return;
    }
    if (!data || length < 5 || length > sizeof serial.frame) {
        ++serial.stats.bad_length;
        return;
    }
    uint32_t expected = data[3] + 3;
    if (length != expected) {
        ++serial.stats.bad_length;
        return;
    }
    uint8_t sum = sum_bytes(data + 2, data[3]);
    uint8_t received[64];
    memcpy(received, data, length);
    if (received[length - 1] != sum) {
        ++serial.stats.bad_checksum;
        return;
    }
    memcpy(serial.frame, data, length);
    serial.size = length;
    ++serial.stats.accepted;
    serial.stats.last_received = received[2];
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
    start_frame(message, command);
    message[3] = length + 2;
    memcpy(message + 4, data, length);
    message[length + 4] = sum_bytes(message + 2, length + 2);
    ++serial.stats.sent;
    serial.stats.last_sent = command;
    serial_write_half_duplex(message, (uint16_t)(length + 5), 0);
}

void process_dock_frame(void)
{
    if (serial.pending) {
        uint8_t command = serial.frame[2];
        uint8_t length = serial.frame[3] < 2 ? 0 : serial.frame[3] - 2;
        ++serial.stats.handled;
        switch (command) {
            case DOCK_STATUS:
                ++serial.stats.status;
                handle_dock_status(serial.frame + 4, length);
                break;
            case DOCK_COLORS:
                ++serial.stats.colors;
                handle_dock_colors(serial.frame + 4, length);
                break;
            default:
                ++serial.stats.unknown;
                break;
        }
        serial.pending = false;
    }
}

void dock_stats(DockStats *out)
{
    if (!out)
        return;
    *out = serial.stats;
    out->pending = serial.pending;
    out->size = serial.size;
}
