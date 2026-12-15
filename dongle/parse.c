#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

RxSlot *volatile frame = 0;
volatile u8 channel_index = 0;
u16 tx_count = 0;

u8 pairing = 1;
Response response;
u32 image_slot;

void restart_timer(u8 fast)
{
    /* Both frame types restart timer 0 at the same offset. */
    if (!fast) {
        timer_period = 380;
        ++normal_frames;
    } else {
        timer_period = 380;
        ++fast_frame_total;
    }
    timer_stop(TIMER0);
    timer0_set_mode(TIMER_MODE_SYSCLK, TIMER_COUNTS_PER_MS - timer_period * TIMER_COUNTS_PER_US,
                    TIMER_COUNTS_PER_MS);
    timer_start(TIMER0);
}

_attribute_ram_code_sec_ void tx_done(void)
{
    reg_gpio_pd_out &= ~BIT(2);
    if (!pairing) {
        link_established = 1;
        ++link_events;
    }
    ++tx_count;
    if (!hold_ticks)
        ++active_tx_total;
    listen();
}

_attribute_ram_code_sec_ void short_reply(void)
{
    reply_size = 3;
    reply_bytes[0] = link_code;
    reply_bytes[1] = sequence;
    reply_bytes[2] = 0;
}

_attribute_ram_code_sec_ int parse_frame(RxSlot *rx)
{
    Packet *packet = &rx->packet;
    u8 type = packet->kind;
    if ((type & RF_KIND_MASK) != RF_KIND_DATA)
        return 0;
    data_frame_seen = 1;
    if ((type & RF_FLAGS_MASK) == RF_FAST_FRAME)
        restart_timer(1);
    else
        restart_timer(0);
    if (pairing)
        expire_pairing();
    /* Both handlers access the same DMA response. Offset the sequence
     * from the actual payload end, including on short replies. */
    enum {
        LENGTH = offsetof(Response, length),
        BODY = offsetof(Response, payload)
    };
    u8 *tx = (u8 *)&response;
    response.type = RF_KIND_DATA;
    ++rx_valid_total;
    if (receiver_config.channel_stats == 1)
        last_rx_rssi = RF_NRF_ESB_PACKET_RSSI_GET(rx->dma);
    route_input(packet->body, packet->radio_length - 1);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++tx_rx_counts[PACKETS_RECEIVED];
    update_channel(packet->body, packet->radio_length - 1);
    u8 size = reply_size;
    memcpy(tx + BODY, reply_bytes, size);
    tx[BODY + size - RF_TRAILER_SIZE] = sequence;
    if (tx[BODY] == SYNC_FIRST && tx[BODY + 1] == SYNC_SECOND)
        response_sync_seen = 1;
    tx[LENGTH] = size + 1;
    response.dma_length = tx[LENGTH] + 1;
    stage_response();
    start_response(tx[LENGTH]);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++tx_rx_counts[PACKETS_SENT];
    return 1;
}
