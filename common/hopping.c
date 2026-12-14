/* Both peers move the requested channel to the end of the scan list.
 * Its first entry then replaces that channel in the active sequence. */
#include <string.h>
#include "hopping.h"
#ifdef F5_DONGLE
#include "receiver.h"
#else
#include "app.h"
#endif

static const u8 hopping[CHANNEL_COUNT] = DEFAULT_HOPS;
static const u8 scan[SCAN_COUNT] = DEFAULT_SCAN;
static u8 scan_order[SCAN_COUNT] = DEFAULT_SCAN;

void reset_channels(void)
{
#ifdef F5_CONTROLLER
    hop_state = HOP_IDLE;
    target_channel_index = 0;
    hop_holdoff = 0;
    rf_hop_phase = 0;
#else
    link_code = RF_SYNC;
    last_request = 0;
#endif
    memcpy(hop_channels, hopping, sizeof hopping);
    memcpy(scan_order, scan, sizeof scan);
}

#ifdef F5_CONTROLLER
void drop_link(void)
{
    rf_hop_position = 0;
    peer_synced = 0;
    active_ticks = 0;
    link_seen = 0;
    reset_channels();
}
#endif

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
