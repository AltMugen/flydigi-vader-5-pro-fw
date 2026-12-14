#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "radio_frame.h"

ReceiverSettings settings;
u8 reply_size;
u32 session_tick;

_attribute_ram_code_sec_ int verify_frame(const u8 *data)
{
    return frame_checksum_error(data);
}

_attribute_ram_code_sec_ void rx_done(void)
{
    phase = TX_RECEIVED;
    ++rx_count;
    reg_gpio_pa_out |= BIT(4);
    /* Hand the other DMA slot to the radio before parsing this frame. */
    frame = &slots[slot];
    slot = (slot + 1) & (RX_SLOT_COUNT - 1);
    rf_rx_buffer_set(slots[slot].dma, sizeof slots[0], 0);
    RxSlot *rx = frame;
    if (RF_NRF_ESB_PACKET_CRC_OK(rx->dma) && RF_NRF_ESB_PACKET_LENGTH_OK(rx->dma)) {
        int accepted = pairing && (rx->packet.kind & RF_KIND_MASK) == RF_KIND_PAIR
                           ? accept_pair(rx)
                           : parse_frame(rx);
        if (accepted)
            idle_time = 0;
        /* Reload the shared pointer after dispatch, as in the stock ISR. */
        rx = frame;
    } else
        ++rx_bad_checksums;
    rx->dma[0] = 1;
    reg_gpio_pa_out &= ~BIT(4);
}
