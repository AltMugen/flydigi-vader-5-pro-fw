/* Select the next radio reply and service the input timers. */
#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "receiver.h"
#include "reports.h"
#include "pending.h"
#include "axes.h"
#include "report_cache.h"

u8 secondary[REPLY_CAPACITY];
Pending pending[PENDING_SLOTS] = {{.length = 0}};

static void select_response(ReplyKind kind)
{
    if (sent_kind == REPLY_TIMED) {
        next_kind = kind;
        next_command_slot = NO_SLOT;
        next_command_token = 0;
        next_available = kind != REPLY_NONE && kind != REPLY_TIMED;
    } else {
        next_kind = REPLY_NONE;
        next_command_slot = NO_SLOT;
        next_command_token = 0;
        next_available = 0;
        sent_kind = kind;
        last_sent_sequence = sequence;
        sent_command_slot = NO_SLOT;
        sent_token = 0;
    }
}

void set_axes(const u16 src[4], s16 dst[4], unsigned mode, unsigned sample)
{
    int index = mode;
    if (!AXIS_MODE_VALID(mode))
        index = AXIS_MODE_DEFAULT;
    unsigned mask = axis_table[index].mask;
    int limit = axis_table[index].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = src[i];
        s16 value = abs(raw) & mask;
        dst[i] = raw > 0 ? value : -value;
        if (dst[i] >= limit)
            dst[i] = 32767;
        else if (dst[i] <= -limit)
            dst[i] = -32768;
        else
            dst[i] += (sample & 1) == 0 ? 1 : -1;
    }
}

void stage_input(void)
{
    stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    desktop_dirty_mask &= ~matched_groups(dirty_groups, &desktop_held, &desktop_input);
}

void init_queues(void)
{
    queue_reset(&radio_tx_queue);
    queue_reset(&usb_reply_queue);
}

void tick_input(void)
{
    if (input_expiry_ticks && !--input_expiry_ticks)
        last_radio_length = 0;
    if (secondary_delay && !--secondary_delay) {
        memset(secondary, 0, sizeof secondary);
    }
}

/* Both stock timer callbacks return immediately. */
void tick_timeout(void) {}
void link_timeout(void) {}

void schedule_response(void)
{
    u8 best = select_pending_slot();
    if (best == NO_SLOT) {
        Command *cmd = queue_front(&radio_tx_queue);
        if (cmd) {
            select_response(REPLY_QUEUED);
            prepare_reply(cmd->data, cmd->length);
        } else if (!special_packet_ready) {
            select_response(REPLY_SHORT);
            prepare_reply(NULL, 0);
        } else {
            select_response(REPLY_SPECIAL);
            prepare_reply(special_packet.bytes, special_output_length);
            special_packet_ready = 0;
        }
    } else {
        u8 token = pending[best].status.token;
        next_kind = REPLY_TIMED;
        next_command_slot = best;
        next_command_token = token;
        next_available = 0;
        prepare_reply(pending[best].bytes, pending[best].length);
    }
}

/* Desktop report comparison and endpoint rotation. */
int report_changed(const u8 *report, u8 n)
{
    return update_report_cache(&last_radio_length, report, n);
}

void desktop_timer(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    if (!desktop_empty(&desktop_held) && last_desktop_tick &&
        clock_time_exceed(last_desktop_tick, 200000)) {
        clear_desktop(&desktop_held);
        desktop_idle_frames = 0;
        stage_input();
    }
    if (!desktop_dirty_mask)
        return;
    int pos = next_desktop;
    for (u8 i = 0; i < DESKTOP_SLOTS; i++, pos++) {
        u8 index = pos & (DESKTOP_SLOTS - 1);
        u8 group = group_masks[index];
        if (!(desktop_dirty_mask & group))
            continue;
        dirty_groups |= group;
        if (!send_hid_slot(index)) {
            dirty_groups &= ~group;
            return;
        }
        record_desktop(index, &desktop_input, &desktop_reported);
        desktop_dirty_mask &= ~group;
        next_desktop = (index + 1) & (DESKTOP_SLOTS - 1);
        dirty_groups &= ~group;
        return;
    }
}

const u8 group_masks[DESKTOP_SLOTS] = DESKTOP_GROUPS;
