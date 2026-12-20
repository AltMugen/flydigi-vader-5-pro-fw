#ifndef MAIN_WIRE_H
#define MAIN_WIRE_H

#include <stdbool.h>
#include <stdint.h>

/* The shape of a frame on the serial links and to the host. The serial
 * drivers find frames in the byte stream by it; the protocol code fills and
 * reads them. */

/* Every frame between the MCUs and to the host starts with two sync bytes
 * and the command. Most are REPORT_SIZE long and end with a checksum. */
enum { SYNC_FIRST = 0x5a, SYNC_SECOND = 0xa5 };
enum { REPORT_SIZE = 32, MAX_REQUEST = 27, MAX_REPLY = 26 };

static inline bool has_sync(const uint8_t *frame)
{
    return frame[0] == SYNC_FIRST && frame[1] == SYNC_SECOND;
}

static inline void start_frame(uint8_t *frame, uint8_t command)
{
    frame[0] = SYNC_FIRST;
    frame[1] = SYNC_SECOND;
    frame[2] = command;
}

static inline uint8_t frame_checksum(const uint8_t *frame)
{
    uint8_t sum = 0;
    for (int i = 2; i < REPORT_SIZE - 1; ++i)
        sum += frame[i];
    return sum;
}

/* Closes a REPORT_SIZE frame once its command and payload are in place. */
static inline void finish_frame(uint8_t *frame)
{
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
}

#endif
