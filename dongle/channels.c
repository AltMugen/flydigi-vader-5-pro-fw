/* Receive the controller's channel requests and tune the receiver. */
#include "radio.h"
#include "receiver.h"
#include "reports.h"

int (*pair_callback)(const PairPacket *) = 0;
u16 sent_total = 0;
u8 alternate = 0, last_rx_rssi = 0;
u16 slow_ticks = 0, ota_word = 0;

void update_channel(u8 *data, u8 n)
{
    if (!link_established || !data[n - 1])
        link_code = RF_SYNC;
    else if (data[n - 1] == HOP_SYNC_BYTE) {
        reset_channels();
        link_code = HOP_ACK;
    } else if (data[n - 1] != last_request) {
        last_request = data[n - 1];
        u8 old = data[n - 1] & ~HOP_TOGGLE_BIT;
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
    if (!pairing_started)
        pairing_started = clock_time() | 1;
    else if (pairing && clock_time_exceed(pairing_started, 100000)) {
        pairing = 0;
        pair_state = 0;
    }
}
