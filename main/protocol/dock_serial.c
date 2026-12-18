#include "dock_internal.h"
#include "driver/serial.h"
#include "system/board.h"
#include <string.h>

static uint8_t frame[64];
static uint8_t size;
static volatile uint8_t pending;
static DockStats stats;

static uint8_t checksum(const uint8_t *bytes, uint8_t length)
{
    uint8_t sum = 0;
    for (uint8_t i = 0; i < length; ++i)
        sum += bytes[i];
    return sum;
}

static void receive_dock_frame(const uint8_t *data, uint32_t length)
{
    ++stats.received;
    if (pending == 1) {
        ++stats.busy;
        return;
    }
    if (!data || length < 5 || length > sizeof frame) {
        ++stats.bad_length;
        return;
    }
    uint32_t expected = data[3] + 3;
    if (length != expected) {
        ++stats.bad_length;
        return;
    }
    uint8_t sum = checksum(data + 2, data[3]);
    uint8_t received[64];
    memcpy(received, data, length);
    if (received[length - 1] != sum) {
        ++stats.bad_checksum;
        return;
    }
    memcpy(frame, data, length);
    size = length;
    ++stats.accepted;
    stats.last_received = received[2];
    pending = 1;
}

void dock_serial_init(void)
{
    size = 0;
    pending = 0;
    memset(&stats, 0, sizeof stats);
    uart1_set_callback(receive_dock_frame);
}

void send_dock_frame(uint8_t command, const uint8_t *data, uint8_t length)
{
    uint8_t message[64];
    message[0] = 0x5a;
    message[1] = 0xa5;
    message[2] = command;
    message[3] = length + 2;
    if (length && data)
        memcpy(message + 4, data, length);
    message[length + 4] = checksum(message + 2, length + 2);
    ++stats.sent;
    stats.last_sent = command;
    serial_write_half_duplex(message, (uint16_t)(length + 5), 0);
}

void process_dock_frame(void)
{
    if (pending) {
        uint8_t command = frame[2];
        uint8_t length = frame[3] < 2 ? 0 : frame[3] - 2;
        ++stats.handled;
        switch (command) {
        case DOCK_STATUS:
            ++stats.status;
            handle_dock_status(frame + 4, length);
            break;
        case DOCK_COLORS:
            ++stats.colors;
            handle_dock_colors(frame + 4, length);
            break;
        default:
            ++stats.unknown;
            break;
        }
        pending = 0;
    }
}

void dock_serial_stats(DockStats *out)
{
    if (!out)
        return;
    *out = stats;
    out->pending = pending;
    out->size = size;
}
