#include <string.h>
#include "driver.h"
#include "receiver.h"

ReceiverSettings settings;
u8 reply_size;
u32 session_tick;

_attribute_ram_code_sec_ int verify_frame(u8 *frame)
{
    const short end = frame[4] - 1;
    if (frame[4] > 2) {
        u8 sum = 0;
        for (u8 i = 0; i < end; i++)
            sum += frame[5 + i];
        if (sum != frame[5 + end]) {
            ++rx_bad_checksums;
            return 1;
        }
    }
    return 0;
}

/* DMA addresses on B80 are 32 bits. Each slot includes its receive metadata. */
static inline u8 *rx_buffer(u32 index)
{
    u32 address = index * sizeof slots[0];
    address += (u32)slots;
    return (u8 *)address;
}

_attribute_ram_code_sec_ void rx_done(void)
{
    phase = TX_RECEIVED;
    ++rx_count;
    REG_ADDR8(0x503) |= BIT(4);
    /* Hand the other DMA slot to the radio before parsing this frame. */
    frame = rx_buffer(slot);
    slot = (slot + 1) & 1;
    rf_rx_buffer_set(rx_buffer(slot), sizeof slots[0], 0);
    u8 *packet = frame;
    if (!(packet[packet[0] + 3] & 1) && packet[0] == (packet[4] & 63) + 11) {
        int accepted =
            pairing && (packet[5] & 15) == RF_KIND_PAIR ? accept_pair(packet) : parse_frame(packet);
        if (accepted)
            idle_time = 0;
        /* Reload the shared pointer after dispatch, as in the stock ISR. */
        packet = frame;
    } else
        ++rx_bad_checksums;
    packet[0] = 1;
    REG_ADDR8(0x503) &= ~BIT(4);
}
