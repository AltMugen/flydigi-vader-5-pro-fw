#include "command.h"
#include <string.h>

static uint8_t checksum(const uint8_t *frame)
{
    uint8_t sum = 0;
    for (unsigned i = 2; i < REPORT_SIZE - 1; i++)
        sum += frame[i];
    return sum;
}

int parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                  uint8_t *payload_size)
{
    if (frame[0] != 0x5a || frame[1] != 0xa5)
        return -1;
    if (checksum(frame) != frame[REPORT_SIZE - 1])
        return -1;

    /* Wire length includes the command and length fields. */
    uint8_t size = frame[3] - 2;
    if (size > MAX_REQUEST)
        return -1;
    *command = frame[2];
    *payload_size = size;
    *payload = frame + 4;
    return 0;
}

void build_reply(uint8_t command, uint8_t status, const void *payload, uint8_t size,
                 uint8_t *reply)
{
    memset(reply, 0, REPORT_SIZE);
    reply[0] = 0x5a;
    reply[1] = 0xa5;
    reply[2] = command;
    if (status == 0) {
        reply[3] = 1;
        if (payload && size)
            memcpy(reply + 5, payload, size > MAX_REPLY ? MAX_REPLY : size);
    } else {
        reply[5] = status;
    }
    reply[REPORT_SIZE - 1] = checksum(reply);
}
