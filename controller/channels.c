/* Score missed replies and negotiate channel changes with the receiver. */
#include <string.h>
#include "app.h"

u16 current_misses[CHANNEL_COUNT];
static u16 rolling_misses[CHANNEL_COUNT];
u8 hop_holdoff, rf_hop_phase, rf_hop_position;
static u8 scan_round_count;
u8 target_channel_index = 0xff;
HopState hop_state = HOP_IDLE;

_attribute_ram_code_sec_ u8 next_channel(u8 option, u8 index)
{
    return next_hop(option, index);
}

static void advance_handshake(void)
{
    u8 index = target_channel_index;
    if (hop_state != HOP_REQUEST || IS_FIXED_HOP(index))
        return;
    if (index < CHANNEL_COUNT) {
        rotate_channel(hop_channels[index]);
        hop_state = HOP_COOLDOWN;
    }
}

u8 status_byte(void)
{
    u8 index = target_channel_index;
    HopState state = hop_state;
    if (state == HOP_SYNC)
        return HOP_SYNC_BYTE;
    if (state != HOP_REQUEST || index >= CHANNEL_COUNT || IS_FIXED_HOP(index))
        return 0;
    u8 value = hop_channels[index];
    if (rf_hop_phase == 1)
        value |= HOP_TOGGLE_BIT;
    return value;
}

void link_ack(const u8 *p)
{
    if (*p == HOP_ACK) {
        if (hop_state == HOP_SYNC)
            hop_state = HOP_MONITOR;
        else if (hop_state == HOP_REQUEST)
            advance_handshake();
    }
}

void score_channels(void)
{
    if (hop_state == HOP_MONITOR) {
        ++scan_round_count;
        for (u8 i = 0; i < CHANNEL_COUNT; i++) {
            if (IS_FIXED_HOP(i))
                continue;
            rolling_misses[i] += current_misses[i];
            if (scan_round_count >= SCORE_ROUNDS && rolling_misses[i] >= MISS_THRESHOLD) {
                hop_state = HOP_REQUEST;
                target_channel_index = i;
                hop_holdoff = 0;
                rf_hop_phase = (rf_hop_phase + 1) & 1;
                break;
            }
        }
        if (scan_round_count >= SCORE_ROUNDS) {
            scan_round_count = 0;
            memset(rolling_misses, 0, sizeof rolling_misses);
        }
    } else if (hop_state == HOP_COOLDOWN) {
        if (!hop_holdoff || !--hop_holdoff)
            hop_state = HOP_MONITOR;
    } else if (hop_state == HOP_START_DELAY) {
        if (!hop_holdoff || !--hop_holdoff)
            hop_state = HOP_SYNC;
    }
}

void drop_link(void)
{
    rf_hop_position = 0;
    peer_synced = 0;
    active_ticks = 0;
    link_seen = 0;
    reset_channels();
}
