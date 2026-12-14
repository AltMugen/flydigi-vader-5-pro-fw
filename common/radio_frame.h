#ifndef F5_RADIO_FRAME_H
#define F5_RADIO_FRAME_H

#include "state.h"

int verify_frame(const u8 *data);

enum { RF_LENGTH_OFFSET = offsetof(Packet, radio_length), RF_KIND_OFFSET = offsetof(Packet, kind) };

/* These RAM routines cover the kind and body, excluding the final byte.
 * The active RX handlers use the B80 status flags instead. */
static inline int frame_checksum_error(const u8 *data)
{
    const short end = data[RF_LENGTH_OFFSET] - 1;
    if (data[RF_LENGTH_OFFSET] > 2) {
        u8 sum = 0;
        for (u8 i = 0; i < end; ++i)
            sum += data[RF_KIND_OFFSET + i];
        if (sum != data[RF_KIND_OFFSET + end]) {
            ++rx_bad_checksums;
            return 1;
        }
    }
    return 0;
}

#endif
