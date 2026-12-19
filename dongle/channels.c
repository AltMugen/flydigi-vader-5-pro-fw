/* Receive the controller's channel requests and tune the receiver. */
#include "radio_timing.h"
#include "channels.h"
#include "link.h"

/* Highest channel a controller may request, in MHz above 2400. */
enum { MAX_REQUESTED_CHANNEL = 72 };

volatile u8 channel_index;
u8 last_request, last_rx_rssi;
/* First byte of every reply: RF_SYNC, or HOP_ACK once a channel change is accepted. */
u8 link_code = RF_SYNC;

void update_channel(const u8 *data, u8 n)
{
    if (!link_established || !data[n - 1])
        link_code = RF_SYNC;
    else if (data[n - 1] == HOP_SYNC_BYTE) {
        reset_channels();
        link_code = HOP_ACK;
    } else if (data[n - 1] != last_request) {
        last_request = data[n - 1];
        u8 old = data[n - 1] & ~HOP_TOGGLE_BIT;
        if (old <= MAX_REQUESTED_CHANNEL) {
            rotate_channel(old);
            link_code = HOP_ACK;
        }
    }
}

void tune(u8 channel)
{
    rf_set_channel((s8)hop_channels[channel], 0);
}
