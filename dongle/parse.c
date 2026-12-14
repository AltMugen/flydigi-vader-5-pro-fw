#include <string.h>
#include "driver.h"
#include "receiver.h"

Response response _attribute_aligned_(4);
u32 image_slot;

_attribute_ram_code_sec_ void tx_done(void)
{
    REG_ADDR8(0x51b) &= ~BIT(2);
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
    u8 type = p[5];
    if ((type & 15) != RF_KIND_DATA)
        return 0;
    saw_data = 1;
    if ((type & 0xf0) == 0x80)
        restart_timer(1);
    else
        restart_timer(0);
    if (pairing)
        expire_pairing();
    u8 *tx = (u8 *)&response;
    tx[5] = RF_KIND_DATA;
    ++rx_frames;
    if (receiver_config.channel_stats == 1)
        rssi = p[p[0] + 2];
    route_input(p + 6, p[4] - 1);
    if (receiver_config.packet_counts == 1)
        ++packet_stats.rx;
    update_channel(p + 6, p[4] - 1);
    u8 size = reply_size;
    memcpy(tx + 6, reply_bytes, size);
    tx[size + 4] = sequence;
    if (tx[6] == SYNC_FIRST && tx[7] == SYNC_SECOND)
        saw_sync = 1;
    tx[4] = size + 1;
    response.dma_length = tx[4] + 1;
    stage_response();
    start_response(tx[4]);
    if (receiver_config.packet_counts == 1)
        ++packet_stats.tx;
    return 1;
}
