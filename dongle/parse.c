#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

u8 pairing = 1;
Response response _attribute_aligned_(4);
u32 image_slot;

_attribute_ram_code_sec_ void tx_done(void)
{
    reg_gpio_pd_out &= ~BIT(2);
    if (!pairing) {
        connected = 1;
        ++links;
    }
    ++tx_count;
    if (!hold_ticks)
        ++active_tx;
    listen();
}

_attribute_ram_code_sec_ void short_reply(void)
{
    reply_size = 3;
    reply_bytes[0] = link_code;
    reply_bytes[1] = sequence;
    reply_bytes[2] = 0;
}

_attribute_ram_code_sec_ int parse_frame(u8 *p)
{
    Packet *rx = (Packet *)p;
    u8 type = rx->kind;
    if ((type & RF_KIND_MASK) != RF_KIND_DATA)
        return 0;
    saw_data = 1;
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
        KIND = offsetof(Response, type),
        BODY = offsetof(Response, payload)
    };
    u8 *tx = (u8 *)&response;
    tx[KIND] = RF_KIND_DATA;
    ++rx_frames;
    if (receiver_config.channel_stats == 1)
        rssi = RF_NRF_ESB_PACKET_RSSI_GET(p);
    route_input(rx->body, rx->radio_length - 1);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++packet_stats.rx;
    update_channel(rx->body, rx->radio_length - 1);
    u8 size = reply_size;
    memcpy(tx + BODY, reply_bytes, size);
    tx[BODY + size - RF_TRAILER_SIZE] = sequence;
    if (tx[BODY] == SYNC_FIRST && tx[BODY + 1] == SYNC_SECOND)
        saw_sync = 1;
    tx[LENGTH] = size + 1;
    response.dma_length = tx[LENGTH] + 1;
    stage_response();
    start_response(tx[LENGTH]);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++packet_stats.tx;
    return 1;
}
