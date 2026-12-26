#include "display/board_client.h"
#include "base/ram_code.h"
#include "base/wire.h"
#include "driver/display_bus.h"
#include "system/device.h"
#include <stddef.h>
#include <string.h>

/* The commands of the display board's frames. */
typedef enum {
    SELECT = 0x20,
    PAIR = 0x22,
    IDENTIFY = 0x23,
    EXCHANGE = 0x24,
    ANIMATION = 0x31,
    DISPLAY = 0x32,
    COLORS = 0x33
} BoardCommand;

/* Bytes of an upload that one frame carries. */
enum { CHUNK_SIZE = 24 };

/* A frame to or from the display board. What the payload holds depends on the
 * command and on the direction; the rest of it is zero in what is sent. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2];
    uint8_t command; /* a BoardCommand */
    uint8_t size;    /* REPORT_SIZE */
    union __attribute__((packed)) {
        /* The whole payload. It comes first because a frame that is set up
         * without one has the first member zeroed. */
        uint8_t payload[REPORT_SIZE - 5];
        /* Requests. */
        struct {
            uint8_t version[2], model;
            uint8_t serial[13];
        } identify;
        struct {
            uint8_t group, action; /* action is a BoardAction */
        } select;
        struct {
            uint8_t action; /* a BoardAction */
        } pair;
        BoardDisplay display;
        CompanionOutput output;
        struct {
            uint8_t index, count, size;
            uint8_t data[CHUNK_SIZE];
        } chunk;
        /* Answers. */
        struct {
            uint8_t version[2];
            uint8_t unused; /* 1 when the board is ready; nothing reads it */
        } identity;
        BoardReport report;
        uint8_t accepted;    /* 1 when the board takes the request */
        uint8_t chunk_index; /* the chunk the board took */
    };
    uint8_t checksum;
} BoardFrame;

_Static_assert(sizeof(BoardFrame) == REPORT_SIZE, "display board frame");
_Static_assert(offsetof(BoardFrame, payload) == 4, "display board frame payload");
_Static_assert(sizeof(BoardDisplay) == 5, "display board state");
_Static_assert(sizeof(BoardReport) == 10, "display board report");

static BoardFrame request(BoardCommand command)
{
    return (BoardFrame){.sync = {SYNC_FIRST, SYNC_SECOND}, .command = command, .size = REPORT_SIZE};
}

static bool valid(const BoardFrame *frame)
{
    const uint8_t *bytes = (const uint8_t *)frame;
    return has_sync(bytes) && frame->size == REPORT_SIZE &&
           frame_checksum(bytes) == frame->checksum;
}

/* Sends the request and reads the answer. True when the answer is well formed
 * and belongs to the request's command. */
static RAM_CODE bool transfer(BoardFrame *tx, BoardFrame *rx)
{
    /* The bus writes over tx while it sends it. */
    BoardCommand command = tx->command;
    finish_frame((uint8_t *)tx);
    display_bus_transfer((uint8_t *)tx, sizeof *tx, (uint8_t *)rx, sizeof *rx);
    return valid(rx) && rx->command == command;
}

/* Both the total and the index are one byte on the wire. */
static uint8_t chunk_count(uint16_t length)
{
    return (length + CHUNK_SIZE - 1) / CHUNK_SIZE;
}

static bool upload_chunks(const uint8_t *data, uint16_t length, BoardCommand command)
{
    uint8_t count = chunk_count(length);
    if (!count)
        return false;

    uint8_t index = 0;
    uint16_t offset = 0;
    while (offset < length) {
        uint16_t size = length - offset;
        if (size > CHUNK_SIZE)
            size = CHUNK_SIZE;
        BoardFrame tx = request(command), rx;
        tx.chunk.index = index;
        tx.chunk.count = count;
        tx.chunk.size = size;
        memcpy(tx.chunk.data, data + offset, size);
        finish_frame((uint8_t *)&tx);
        display_bus_transfer_slow((uint8_t *)&tx, sizeof tx, (uint8_t *)&rx, sizeof rx);

        /* The command of the answer is not checked here. */
        if (!valid(&rx) || rx.chunk_index != index)
            return false;
        if (++index == 0)
            return false;
        offset += size;
    }
    return true;
}

bool board_version(const uint8_t *version, uint8_t *out, uint8_t model)
{
    BoardFrame tx = request(IDENTIFY), rx;
    memcpy(tx.identify.version, version, sizeof tx.identify.version);
    tx.identify.model = model;
    memcpy(tx.identify.serial, &device_info()->serial, sizeof tx.identify.serial);
    if (!transfer(&tx, &rx))
        return false;
    memcpy(out, rx.identity.version, sizeof rx.identity.version);
    return true;
}

bool board_select(uint8_t group, BoardAction action, const void *serial, uint8_t length)
{
    /* The firmware checks the serial length here but only IDENTIFY sends it. */
    if (length > 13)
        return false;
    BoardFrame tx = request(SELECT), rx;
    tx.select.group = group;
    tx.select.action = action;
    return transfer(&tx, &rx) && rx.accepted == 1;
}

bool board_pair(BoardAction action)
{
    BoardFrame tx = request(PAIR), rx;
    tx.pair.action = action;
    return transfer(&tx, &rx) && rx.accepted == 1;
}

bool board_display(const BoardDisplay *display)
{
    if (display->enabled > 1)
        return false;
    BoardFrame tx = request(DISPLAY), rx;
    tx.display = *display;
    return transfer(&tx, &rx) && rx.accepted == 1;
}

RAM_CODE bool board_exchange(const CompanionOutput *output, BoardReport *report, bool slow)
{
    BoardFrame rx;
    if (output) {
        BoardFrame tx = request(EXCHANGE);
        tx.output = *output;
        if (!transfer(&tx, &rx))
            return false;
    } else {
        display_bus_receive((uint8_t *)&rx, sizeof rx, slow);
        if (!valid(&rx) || rx.command != EXCHANGE)
            return false;
    }
    *report = rx.report;
    return true;
}

bool upload_animation(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, ANIMATION);
}

#ifdef F5_DYNAMIC_LIGHTING
bool upload_rgb_chunk(const uint8_t colors[30], uint8_t index)
{
    if (index > 1)
        return false;
    BoardFrame tx = request(COLORS), rx;
    tx.chunk.index = index;
    tx.chunk.count = 2;
    tx.chunk.size = index ? 30 - CHUNK_SIZE : CHUNK_SIZE;
    memcpy(tx.chunk.data, colors + index * CHUNK_SIZE, tx.chunk.size);
    finish_frame((uint8_t *)&tx);
    /* Use the normal exchange turnaround. SI acknowledges uploads by
     * chunk index, without echoing the command. */
    display_bus_transfer((uint8_t *)&tx, sizeof tx, (uint8_t *)&rx, sizeof rx);
    return valid(&rx) && rx.chunk_index == index;
}
#endif

bool upload_colors(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, COLORS);
}
