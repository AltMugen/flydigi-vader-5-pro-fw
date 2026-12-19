#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

u16 timer_period = 1000;
static u16 normal_frames, fast_frame_total;
u8 data_frame_seen, response_sync_seen;
u32 active_tx_total;
PacketCounts tx_rx_counts;
static u8 reply_bytes[MAX_OUTPUT_LENGTH];
static u8 reply_size;

/* The shortest data frame carries RF_SYNC and the two trailer bytes. */
enum { MIN_BODY_LENGTH = 1 + RF_TRAILER_SIZE };

void prepare_reply(u8 *p, u8 n)
{
    if (!n || !p) {
        short_reply();
        return;
    }
    reply_size = n;
    p[n - RF_TRAILER_SIZE] = sequence;
    memcpy(reply_bytes, p, n);
}

static void restart_timer(u8 fast)
{
    /* Both frame types restart timer 0 at the same offset. */
    timer_period = 380;
    if (fast)
        ++fast_frame_total;
    else
        ++normal_frames;
    timer_stop(TIMER0);
    timer0_set_mode(TIMER_MODE_SYSCLK, TIMER_COUNTS_PER_MS - timer_period * TIMER_COUNTS_PER_US,
                    TIMER_COUNTS_PER_MS);
    timer_start(TIMER0);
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
    /* radio_length comes from the air. Every handler below trusts it. */
    u8 n = packet->radio_length - 1;
    if (n < MIN_BODY_LENGTH || n > sizeof packet->body)
        return 0;
    data_frame_seen = 1;
    restart_timer((type & RF_FLAGS_MASK) == RF_FAST_FRAME);
    if (pairing)
        expire_pairing();
    response.type = RF_KIND_DATA;
    ++rx_valid_total;
    if (receiver_config.channel_stats == 1)
        last_rx_rssi = RF_TPLL_PACKET_RSSI_GET(rx->dma);
    route_input(packet->body, n);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++tx_rx_counts.received;
    update_channel(packet->body, n);
    u8 size = reply_size;
    memcpy(response.payload, reply_bytes, size);
    /* A short frame can place the sequence before the start of the payload. */
    u8 *frame_bytes = (u8 *)&response;
    frame_bytes[offsetof(Response, payload) + size - RF_TRAILER_SIZE] = sequence;
    if (response.payload[0] == SYNC_FIRST && response.payload[1] == SYNC_SECOND)
        response_sync_seen = 1;
    response.length = size + 1;
    response.dma_length = response.length + 1;
    stage_response();
    start_response(response.length);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++tx_rx_counts.sent;
    return 1;
}
