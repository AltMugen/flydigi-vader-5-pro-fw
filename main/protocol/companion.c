#include "companion.h"
#include "command.h"
#include "transport.h"
#include "system/device.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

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

static int radio_connected(const uint8_t *frame)
{
    if (frame[5] != 1)
        return 0;
    return 1;
}

static int is_resolution_request(const uint8_t *frame)
{
    if (frame[3] == 6)
        return 1;
    return 0;
}

uint8_t handle_companion(uint8_t *frame)
{
    if (frame[3] == 0xf0) {
        uint8_t state;
        if (frame[4] == 1) {
            state = 1;
        } else if (frame[4] == 2) {
            if (radio_connected(frame))
                state = 1;
            else if (frame[5] == 2)
                state = 2;
            else if (frame[5] == 0)
                state = 0;
            else
                return 0;
        } else {
            return 0;
        }

        DeviceInfo info = *device_info();
        memcpy(info.radio_version, frame + 6, 2);
        update_record(UPDATE_DEVICE, &info, sizeof info, 0);
        uint8_t radio;
        if (frame[4] == 1) {
            radio = 0;
        } else {
            if (frame[4] == 2 && companion_mode() == 2)
                return 0;
            if (link_state()->mode != 1 && link_state()->mode != 3)
                return 0;
            radio = 1;
        }
        request_pairing(radio, state);
    } else if (frame[3] == 4) {
        if (frame[4] == 1)
            memset(frame + 4, 0, REPORT_SIZE - 4);
    } else if (is_resolution_request(frame)) {
        if (frame[4] == 1)
            frame[4] = resolution();
    } else {
        return 0;
    }
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
    return 1;
}
