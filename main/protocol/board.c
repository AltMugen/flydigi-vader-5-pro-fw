#include "board.h"
#include "command.h"
#include "system/board.h"
#include "system/device.h"
#include <string.h>

enum {
    SELECT = 0x20,
    PAIR = 0x22,
    IDENTIFY = 0x23,
    EXCHANGE = 0x24,
    ANIMATION = 0x31,
    DISPLAY = 0x32,
    COLORS = 0x33,
    CHUNK_SIZE = 24
};

static inline uint8_t checksum(const uint8_t *bytes, uint8_t length)
{
    uint8_t sum = 0;
    for (int i = 0; i < length; ++i)
        sum += bytes[i];
    return sum;
}

static int valid(const uint8_t *frame)
{
    if (frame[0] != 0x5a || frame[1] != 0xa5 || frame[3] != REPORT_SIZE)
        return 0;
    if (checksum(frame + 2, REPORT_SIZE - 3) != frame[REPORT_SIZE - 1])
        return 0;
    return 1;
}

static void transfer(uint8_t *tx, uint8_t *rx)
{
    tx[REPORT_SIZE - 1] = checksum(tx + 2, REPORT_SIZE - 3);
    board_transfer(tx, rx, REPORT_SIZE);
}

static uint8_t chunk_count(const uint8_t *data, uint16_t length)
{
    if (!data || !length)
        return 0;
    /* Both the total and the index are one byte on the wire. */
    return (length + CHUNK_SIZE - 1) / CHUNK_SIZE;
}

static int upload_chunks(const uint8_t *data, uint16_t length, uint8_t command)
{
    uint8_t count = chunk_count(data, length);
    if (count) {
        uint8_t index = 0;
        uint16_t offset = 0;
        while (offset < length) {
            uint16_t size = length - offset;
            if (size > CHUNK_SIZE)
                size = CHUNK_SIZE;
            uint8_t tx[REPORT_SIZE] = {0x5a, 0xa5, command, REPORT_SIZE};
            uint8_t rx[REPORT_SIZE];
            tx[4] = index;
            tx[5] = count;
            tx[6] = size;
            memcpy(tx + 7, data + offset, size);
            tx[REPORT_SIZE - 1] = checksum(tx + 2, REPORT_SIZE - 3);
            board_transfer_slow(tx, rx, REPORT_SIZE);

            if (!valid(rx) || rx[4] != index)
                return 0;
            if (++index == 0)
                return 0;
            offset += size;
        }
        return 1;
    }
    return 0;
}

int identify_board(const uint8_t *version, BoardIdentity *identity, uint8_t model)
{
    if (!identity)
        return 0;
    uint8_t tx[REPORT_SIZE] = {0};
    uint8_t rx[REPORT_SIZE];
    tx[0] = 0x5a;
    tx[1] = 0xa5;
    tx[2] = IDENTIFY;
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
        return 1;
    }
    return 0;
}

int board_version(const uint8_t *version, uint8_t *out, uint8_t model)
{
    BoardIdentity identity;
    if (!out)
        return 0;
    int ok = identify_board(version, &identity, model);
    if (ok)
        memcpy(out, identity.version, 2);
    return ok;
}

int board_select(uint8_t mode, uint8_t action, const void *serial, uint8_t length)
{
    /* The firmware checks the serial length here but only IDENTIFY sends it. */
    if (length > 13)
        return 0;
    uint8_t tx[REPORT_SIZE];
    memset(tx, 0, sizeof tx);
    uint8_t rx[REPORT_SIZE];
    tx[0] = 0x5a;
    tx[1] = 0xa5;
    tx[2] = SELECT;
    tx[3] = REPORT_SIZE;
    tx[4] = mode;
    tx[5] = action;
    transfer(tx, rx);
    if (valid(rx) && rx[2] == SELECT)
        return rx[4] == 1;
    return 0;
}

int board_pair(uint8_t action)
{
    uint8_t tx[REPORT_SIZE] = {0x5a, 0xa5, PAIR, REPORT_SIZE, action};
    uint8_t rx[REPORT_SIZE];
    transfer(tx, rx);
    if (!valid(rx) || rx[2] != PAIR)
        return 0;
    return rx[4] == 1;
}

int board_display(const BoardDisplay *display)
{
    uint8_t tx[REPORT_SIZE] = {0}, rx[REPORT_SIZE] = {0};
    uint8_t ok = 0;
    if (!display || display->enabled > 1)
        return 0;
    tx[0] = 0x5a;
    tx[1] = 0xa5;
    tx[2] = DISPLAY;
    tx[3] = REPORT_SIZE;
    memcpy(tx + 4, display, sizeof *display);
    transfer(tx, rx);
    if (valid(rx) && rx[2] == DISPLAY)
        ok = rx[4] == 1;
    return ok;
}

int board_exchange(const CompanionOutput *output, BoardReport *report, uint8_t slow)
{
    if (!report)
        return 0;
    uint8_t tx[REPORT_SIZE], rx[REPORT_SIZE];
    if (output) {
        memset(tx, 0, sizeof tx);
        tx[0] = 0x5a;
        tx[1] = 0xa5;
        tx[2] = EXCHANGE;
        tx[3] = REPORT_SIZE;
        memcpy(tx + 4, output, sizeof *output);
        transfer(tx, rx);
    } else {
        board_receive(rx, REPORT_SIZE, slow);
    }
    if (!valid(rx) || rx[2] != EXCHANGE)
        return 0;
    memcpy(report, rx + 4, sizeof *report);
    return 1;
}

int upload_animation(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, ANIMATION);
}

int upload_colors(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, COLORS);
}
