#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "receiver.h"
#include "reports.h"
#include "scheduler.h"
#include "legacy.h"
#include "axes.h"
#include "report_cache.h"

u8 default_input_mode = 1;
u8 axis_filter_mode = 2;
u8 input_ready, ef_ready, ef_data[40];
u8 version_reply_needed;
static VersionReply version_buffer;
u8 desktop_idle_frames, dirty_groups;
static u32 desktop_timer_tick;
u8 secondary[REPLY_CAPACITY];
static u8 last_radio_length;
u16 input_expiry_ticks;
u16 secondary_delay;

/* The motion cache stores Y before X for each stick. */
typedef union {
    struct {
        u16 ly, lx, ry, rx;
    };
    u16 values[4];
} StickState;
STATIC_ASSERT(stick_order, sizeof(StickState) == 8 && offsetof(StickState, lx) == 2 &&
                              offsetof(StickState, ry) == 4 && offsetof(StickState, rx) == 6);

static StickState previous_axes, stick_positions;
MotionState motion_state;
static u8 motion_step_count;
u32 motion_first_tick;
static u32 motion_tick, motion_step_tick;

LegacyInput controller_state;
InputBuffer input_buffer;

void init_input_state(void)
{
    reset_legacy_input(&controller_state, default_input_mode);
}

enum { MOTION_INTERVAL_US = 1000, MOTION_REPEAT_STEPS = 200, MOTION_THRESHOLD = 100 };

/* Keep the cache in Y/X order and the USB bytes in X/Y order. */
static inline void put_axes(const s16 *a)
{
    u16 *axes = input_buffer.pad.axes;
    axes[0] = a[1];
    axes[1] = a[0];
    axes[2] = a[3];
    axes[3] = a[2];
}

void service_motion(void)
{
    s16 axes[4] = {0};
    MotionState phase = motion_state;
    if (phase == MOTION_IDLE)
        return;
    if (phase == MOTION_WAIT) {
        if (clock_time_exceed(motion_tick, MOTION_INTERVAL_US)) {
            motion_first_tick = motion_tick;
            set_axes(stick_positions.values, axes, axis_filter_mode, 1);
            put_axes(axes);
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_state = MOTION_REPEAT;
            motion_step_tick = clock_time();
            motion_step_count = 0;
        }
    } else if (clock_time_exceed(motion_step_tick, MOTION_INTERVAL_US)) {
        set_axes(stick_positions.values, axes, axis_filter_mode, motion_step_count);
        put_axes(axes);
        if (phase == MOTION_REPEAT) {
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_step_tick = clock_time();
            if (++motion_step_count >= MOTION_REPEAT_STEPS) {
                motion_step_count = 0;
                if (motion_state)
                    motion_state = MOTION_IDLE;
            }
        }
    }
}

void reset_motion(void)
{
    memset(&previous_axes, 0, sizeof previous_axes);
    memset(&stick_positions, 0, sizeof stick_positions);
    motion_state = MOTION_IDLE;
    motion_tick = 0;
}

static inline void service_ep3(void)
{
    if (version_reply_needed) {
        memset(&version_buffer, 0, sizeof version_buffer);
        fill_version_reply(&version_buffer, VERSION_RECEIVER, RECEIVER_VERSION_LO, RECEIVER_VERSION_HI);
        send_controller((const u8 *)&version_buffer, sizeof version_buffer);
        version_reply_needed = 0;
    }
    if (queue_size(&usb_reply_queue)) {
        Command *cmd = queue_front(&usb_reply_queue);
        if (cmd->length > REPORT_SIZE)
            cmd->length = REPORT_SIZE;
        u8 report[REPLY_CAPACITY] = {0};
        memcpy(report, cmd->data, cmd->length);
        if (send_controller(report, cmd->length) == 1)
            queue_pop(&usb_reply_queue);
    } else if (ef_ready) {
        /* A busy endpoint still consumes the pending report in this release. */
        send_controller(ef_data, REPORT_SIZE);
        ef_ready = 0;
    }
}

/* Compare unsigned coordinates, including across a sign change. */
static inline void track_motion(void)
{
    const u16 *axis = input_buffer.pad.axes;
    stick_positions.lx = axis[0];
    stick_positions.ly = axis[1];
    stick_positions.rx = axis[2];
    stick_positions.ry = axis[3];
    motion_state = MOTION_IDLE;
    for (int i = 0; i < 4; i++) {
        if (previous_axes.values[i] != stick_positions.values[i] &&
            abs(previous_axes.values[i] - stick_positions.values[i]) > MOTION_THRESHOLD) {
            previous_axes = stick_positions;
            motion_state = MOTION_WAIT;
            motion_tick = clock_time();
            break;
        }
    }
}

static inline void service_gamepad(void)
{
    filter_axes(input_buffer.pad.axes, axis_filter_mode);
    int ok = send_xinput(input_buffer.xinput, XINPUT_SIZE);
    if (ok == 1) {
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_SENT);
    } else if (receiver_config.report_stats == REPORT_STATS_RUNNING)
        count_report(REPORT_BUSY);
    input_ready = 0;
    track_motion();
}

void service_input(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    service_ep3();
    if (input_ready)
        service_gamepad();
    if (clock_time_exceed(desktop_timer_tick, 1000)) {
        desktop_timer_tick = clock_time();
        desktop_timer();
    }
}

void tick_input(void)
{
    if (input_expiry_ticks && !--input_expiry_ticks)
        last_radio_length = 0;
    if (secondary_delay && !--secondary_delay) {
        memset(secondary, 0, sizeof secondary);
    }
}

void stage_input(void)
{
    stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    desktop_dirty_mask &= ~matched_groups(dirty_groups, &desktop_held, &desktop_input);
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
