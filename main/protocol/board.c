#include "board.h"
#include "command.h"
#include "system/board.h"
#include "system/device.h"
#include <string.h>

enum {
    SELECT = 0x20, PAIR = 0x22, IDENTIFY = 0x23, EXCHANGE = 0x24,
    ANIMATION = 0x31, DISPLAY = 0x32, COLORS = 0x33,
    CHUNK_SIZE = 24
};

static int valid(const uint8_t *frame)
{
    if (frame[0] != 0x5a || frame[1] != 0xa5 || frame[3] != REPORT_SIZE)
        return 0;
    if (frame_checksum(frame) != frame[REPORT_SIZE - 1])
        return 0;
    return 1;
}

static void transfer(uint8_t *tx, uint8_t *rx)
{
    tx[REPORT_SIZE - 1] = frame_checksum(tx);
    board_transfer(tx, rx, REPORT_SIZE);
}

int upload_chunks(const uint8_t *data, uint16_t length, uint8_t command);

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
        memcpy(tx + 4, version, 2);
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
    if (rx[0] != 0x5a || rx[1] != 0xa5 || rx[3] != REPORT_SIZE)
        return 0;
    if (frame_checksum(rx) != rx[REPORT_SIZE - 1])
        return 0;
    if (rx[2] == SELECT)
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

int upload_animation(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, ANIMATION);
}

int upload_colors(const uint8_t *data, uint16_t length)
{
    return upload_chunks(data, length, COLORS);
}
