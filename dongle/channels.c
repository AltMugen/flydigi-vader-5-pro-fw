/* Receiver hop sequence and channel replacement requests. */
#include <string.h>
#include "radio.h"
#include "receiver.h"

static const u8 hopping[CHANNEL_COUNT] = DEFAULT_HOPS;
static const u8 scan[SCAN_COUNT] = DEFAULT_SCAN;
static u8 scan_order[SCAN_COUNT] = DEFAULT_SCAN;

void reset_channels(void)
{
    link_code = RF_SYNC;
    last_request = 0;
    memcpy(hop_channels, hopping, sizeof hopping);
    memcpy(scan_order, scan, sizeof scan);
}

void rotate_channel(u8 old)
{
    int i;
    for (i = 0; i < SCAN_COUNT; i++)
        if (scan_order[i] == old)
            break;
    if (i == SCAN_COUNT)
        return;
    for (; i < SCAN_COUNT - 1; i++)
        scan_order[i] = scan_order[i + 1];
    scan_order[SCAN_COUNT - 1] = old;
    if (!scan_order[0])
        return;
    for (i = 0; i < CHANNEL_COUNT; i++) {
        if (hop_channels[i] == old) {
            hop_channels[i] = scan_order[0];
            break;
        }
    }
}

void update_channel(u8 *data, u8 n)
{
    if (!connected || !data[n - 1])
        link_code = RF_SYNC;
    else if (data[n - 1] == HOP_SYNC_BYTE) {
        reset_channels();
        link_code = HOP_ACK;
    } else if (data[n - 1] != last_request) {
        last_request = data[n - 1];
        u8 old = data[n - 1] & 127;
        if (old <= 72) {
            rotate_channel(old);
            link_code = HOP_ACK;
        }
    }
}

void tune(s8 channel, u16 flags)
{
    (void)flags;
    rf_set_channel((s8)hop_channels[(u8)channel], 0);
}

void expire_pairing(void)
{
    if (!pair_start)
        pair_start = clock_time() | 1;
    else if (pairing && clock_time_exceed(pair_start, 100000)) {
        pairing = 0;
        pair_state = 0;
    }
}
