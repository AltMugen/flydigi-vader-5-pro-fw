#include "companion.h"
#include "command.h"
#include "transport.h"
#include "system/settings.h"

static uint8_t resolution(void)
{
    uint8_t bits = settings()->global.stick_bits;
    switch (bits) {
    case 8:
        return 1;
    case 10:
        return 2;
    case 12:
        return 3;
    case 9:
        return 4;
    case 11:
        return 5;
    case 1: case 2: case 3: case 4: case 5:
        return bits;
    default:
        return 2;
    }
}

void send_status_request(void)
{
    uint8_t frame[REPORT_SIZE] = {0};
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = COMPANION_COMMAND;
    frame[3] = 4;
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
    queue_priority(frame);
}

void send_resolution(void)
{
    uint8_t frame[REPORT_SIZE] = {0};
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = COMPANION_COMMAND;
    frame[3] = 6;
    frame[4] = resolution();
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
    queue_priority(frame);
}
