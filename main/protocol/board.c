#include "protocol/board.h"
#include "driver/display_bus.h"
#include "protocol/command.h"
#include "system/device.h"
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

static bool valid(const uint8_t *frame)
{
    if (!has_sync(frame) || frame[3] != REPORT_SIZE)
        return false;
    if (frame_checksum(frame) != frame[REPORT_SIZE - 1])
        return false;
    return true;
}

static void transfer(uint8_t *tx, uint8_t *rx)
{
    finish_frame(tx);
    display_bus_transfer(tx, REPORT_SIZE, rx, REPORT_SIZE);
}

static uint8_t chunk_count(const uint8_t *data, uint16_t length)
{
    if (!data || !length)
        return 0;
    /* Both the total and the index are one byte on the wire. */
    return (length + CHUNK_SIZE - 1) / CHUNK_SIZE;
}

static bool upload_chunks(const uint8_t *data, uint16_t length, BoardCommand command)
{
    uint8_t count = chunk_count(data, length);
    if (count) {
        uint8_t index = 0;
        uint16_t offset = 0;
        while (offset < length) {
            uint16_t size = length - offset;
            if (size > CHUNK_SIZE)
                size = CHUNK_SIZE;
            uint8_t tx[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, command, REPORT_SIZE};
            uint8_t rx[REPORT_SIZE];
            tx[4] = index;
            tx[5] = count;
            tx[6] = size;
            memcpy(tx + 7, data + offset, size);
            finish_frame(tx);
            display_bus_transfer_slow(tx, REPORT_SIZE, rx, REPORT_SIZE);

            if (!valid(rx) || rx[4] != index)
                return false;
            if (++index == 0)
                return false;
            offset += size;
        }
        return true;
    }
    return false;
}

bool identify_board(const uint8_t *version, BoardIdentity *identity, uint8_t model)
{
    if (!identity)
        return false;
    uint8_t tx[REPORT_SIZE] = {0};
    uint8_t rx[REPORT_SIZE];
    start_frame(tx, IDENTIFY);
    tx[3] = REPORT_SIZE;
    if (version) {
        tx[4] = version[0];
        tx[5] = version[1];
        tx[6] = model;
        memcpy(tx + 7, &device_info()->serial, 13);
    }
    transfer(tx, rx);
    if (valid(rx) && rx[2] == IDENTIFY) {
        memcpy(identity->version, rx + 4, 2);
        identity->ready = rx[6] == 1;
        return true;
    }
    return false;
}

bool board_version(const uint8_t *version, uint8_t *out, uint8_t model)
{
    BoardIdentity identity;
    if (!out)
        return false;
    bool ok = identify_board(version, &identity, model);
    if (ok)
        memcpy(out, identity.version, 2);
    return ok;
}

bool board_select(uint8_t group, BoardAction action, const void *serial, uint8_t length)
{
    /* The firmware checks the serial length here but only IDENTIFY sends it. */
    if (length > 13)
        return false;
    uint8_t tx[REPORT_SIZE];
    memset(tx, 0, sizeof tx);
    uint8_t rx[REPORT_SIZE];
    start_frame(tx, SELECT);
    tx[3] = REPORT_SIZE;
    tx[4] = group;
    tx[5] = action;
    transfer(tx, rx);
    if (valid(rx) && rx[2] == SELECT)
        return rx[4] == 1;
    return false;
}

bool board_pair(BoardAction action)
{
    uint8_t tx[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, PAIR, REPORT_SIZE, action};
    uint8_t rx[REPORT_SIZE];
    transfer(tx, rx);
    if (!valid(rx) || rx[2] != PAIR)
        return false;
    return rx[4] == 1;
}

bool board_display(const BoardDisplay *display)
{
    uint8_t tx[REPORT_SIZE] = {0}, rx[REPORT_SIZE] = {0};
    bool ok = false;
    if (!display || display->enabled > 1)
        return false;
    start_frame(tx, DISPLAY);
    tx[3] = REPORT_SIZE;
    memcpy(tx + 4, display, sizeof *display);
    transfer(tx, rx);
    if (valid(rx) && rx[2] == DISPLAY)
        ok = rx[4] == 1;
    return ok;
}

bool board_exchange(const CompanionOutput *output, BoardReport *report, bool slow)
{
    if (!report)
        return false;
    uint8_t tx[REPORT_SIZE], rx[REPORT_SIZE];
    if (output) {
        memset(tx, 0, sizeof tx);
        start_frame(tx, EXCHANGE);
        tx[3] = REPORT_SIZE;
        memcpy(tx + 4, output, sizeof *output);
        transfer(tx, rx);
    } else {
        display_bus_receive(rx, REPORT_SIZE, slow);
    }
    if (!valid(rx) || rx[2] != EXCHANGE)
        return false;
    memcpy(report, rx + 4, sizeof *report);
    return true;
}

bool upload_animation(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, ANIMATION);
}

bool upload_colors(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, COLORS);
}
