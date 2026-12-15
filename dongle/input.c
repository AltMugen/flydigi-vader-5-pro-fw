#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "receiver.h"
#include "reports.h"
#include "scheduler.h"
#include "legacy.h"
#include "axes.h"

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
    u8 *axes = input_buffer.raw + offsetof(XReport, axes);
    put_le16(axes, a[1]);
    put_le16(axes + 2, a[0]);
    put_le16(axes + 4, a[3]);
    put_le16(axes + 6, a[2]);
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
    const u8 *axis = input_buffer.xinput + offsetof(XReport, axes);
    stick_positions.lx = get_le16(axis);
    stick_positions.ly = get_le16(axis + 2);
    stick_positions.rx = get_le16(axis + 4);
    stick_positions.ry = get_le16(axis + 6);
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
    /* TC32 generates different packed loads through input_buffer.pad. */
    XReport *pad = (XReport *)input_buffer.xinput;
    filter_axes(pad->axes, axis_filter_mode);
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
