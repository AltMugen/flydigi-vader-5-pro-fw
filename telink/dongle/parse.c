/* Validate a received data frame and build the reply to it. */
#include <string.h>
#include "driver.h"
#include "settings.h"
#include "radio.h"
#include "pairing.h"
#include "parse.h"
#include "route.h"
#include "channels.h"
#include "status.h"
#include "scheduler.h"

PacketCounts tx_rx_counts;
static u8 reply_bytes[MAX_OUTPUT_LENGTH];
static u8 reply_size;

/* The shortest data frame carries RF_SYNC and the two trailer bytes. */
enum { MIN_BODY_LENGTH = 1 + RF_TRAILER_SIZE, TICK_AFTER_FRAME_US = 380 };

void prepare_reply(const u8 *p, u8 n)
{
    if (!n || !p) {
        short_reply();
        return;
    }
    reply_size = n;
    /* USB retries compare against the original queue entry. */
    memcpy(reply_bytes, p, n);
    reply_bytes[n - RF_TRAILER_SIZE] = sequence;
}

/* Align the 1 ms tick to the controller: it next fires shortly after this frame. */
static void restart_timer(void)
{
    timer_stop(TIMER0);
    timer0_set_mode(TIMER_MODE_SYSCLK,
                    TIMER_COUNTS_PER_MS - TICK_AFTER_FRAME_US * TIMER_COUNTS_PER_US,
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

void discard_reply_command(u8 command)
{
    if (reply_size >= offsetof(Report, command) + 1 + RF_TRAILER_SIZE &&
        reply_bytes[0] == SYNC_FIRST && reply_bytes[1] == SYNC_SECOND &&
        reply_bytes[offsetof(Report, command)] == command)
        short_reply();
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
    restart_timer();
    if (pairing)
        expire_pairing();
    response.type = RF_KIND_DATA;
    ++rx_valid_total;
    if (receiver_config.channel_stats)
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
    response.length = size + 1;
    response.dma_length = response.length + 1;
    stage_response();
    start_response(response.length);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        ++tx_rx_counts.sent;
    return 1;
}
