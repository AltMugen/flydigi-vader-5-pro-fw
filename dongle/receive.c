#include "driver.h"
#include "receiver.h"
#include "radio_frame.h"

u16 vendor_offset = 0;

u8 reserved_before_slot[40];
u32 rx_slot_index;

_attribute_ram_code_sec_ int verify_frame(const u8 *data)
{
    return frame_checksum_error(data);
}

_attribute_ram_code_sec_ void rx_done(void)
{
    phase = TX_RECEIVED;
    ++rx_frame_irqs;
    reg_gpio_pa_out |= BIT(4);
    /* Hand the other DMA slot to the radio before parsing this frame. */
    frame = &slots[rx_slot_index];
    rx_slot_index = (rx_slot_index + 1) & (RX_SLOT_COUNT - 1);
    rf_rx_buffer_set(slots[rx_slot_index].dma, sizeof slots[0], 0);
    RxSlot *rx = frame;
    if (RF_NRF_ESB_PACKET_CRC_OK(rx->dma) && RF_NRF_ESB_PACKET_LENGTH_OK(rx->dma)) {
        int accepted = pairing && (rx->packet.kind & RF_KIND_MASK) == RF_KIND_PAIR
                           ? accept_pair(rx)
                           : parse_frame(rx);
        if (accepted)
            idle_time_ms = 0;
        /* Reload the shared pointer after dispatch, as in the stock ISR. */
        rx = frame;
    } else
        ++rx_bad_checksums;
    rx->dma[0] = 1;
    reg_gpio_pa_out &= ~BIT(4);
}
