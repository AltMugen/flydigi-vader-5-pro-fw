/* Controller input on its way to the USB endpoints. */
#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "irq.h"
#include "settings.h"
#include "radio.h"
#include "status.h"
#include "input.h"
#include "scheduler.h"
#include "axes.h"
#include "report_cache.h"
#include "desktop.h"
#include "usb_device.h"
#include "usb_hid.h"

enum { REPLY_CAPACITY = 35, DESKTOP_TICK_US = 1000 };
enum { MOTION_INTERVAL_US = 1000, MOTION_REPEAT_STEPS = 200, MOTION_THRESHOLD = 100 };

u8 stick_resolution = 2;
u8 input_ready, dinput_ready, dinput_data[40];
u8 version_reply_needed;
static VersionReply version_buffer;
u8 desktop_idle_frames;
static u32 desktop_timer_tick;
static u8 last_radio_length;
u16 input_expiry_ticks;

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
static u32 motion_tick, motion_step_tick;

InputBuffer input_buffer;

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
            set_axes(stick_positions.values, axes, stick_resolution, 1);
            put_axes(axes);
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_state = MOTION_REPEAT;
            motion_step_tick = clock_time();
            motion_step_count = 0;
        }
    } else if (clock_time_exceed(motion_step_tick, MOTION_INTERVAL_US)) {
        set_axes(stick_positions.values, axes, stick_resolution, motion_step_count);
        put_axes(axes);
        if (phase == MOTION_REPEAT) {
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_step_tick = clock_time();
            if (++motion_step_count >= MOTION_REPEAT_STEPS) {
                motion_step_count = 0;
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

static inline void service_replies(void)
{
    if (version_reply_needed) {
        memset(&version_buffer, 0, sizeof version_buffer);
        fill_version_reply(&version_buffer, VERSION_RECEIVER, RECEIVER_VERSION_LO,
                           RECEIVER_VERSION_HI);
        send_controller((const u8 *)&version_buffer, sizeof version_buffer);
        version_reply_needed = 0;
    }
    if (queue_size(&usb_reply_queue)) {
        Command *cmd = queue_front(&usb_reply_queue);
        if (cmd->length > REPORT_SIZE)
            cmd->length = REPORT_SIZE;
        u8 report[REPLY_CAPACITY] = {0};
        memcpy(report, cmd->data, cmd->length);
        if (send_controller(report, cmd->length))
            queue_pop(&usb_reply_queue);
    } else if (dinput_ready) {
        u8 report[REPORT_SIZE];
        u8 irq = irq_disable();
        memcpy(report, dinput_data, sizeof report);
        dinput_ready = 0;
        irq_restore(irq);
        if (!send_controller(report, sizeof report))
            dinput_ready = 1;
    }
}

/* Compare unsigned coordinates, including across a sign change. */
static inline void track_motion(const u16 *axis)
{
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

/* The radio interrupt replaces the report and sets the flag again. Take both
 * at once, and keep the flag when the host has not collected the previous
 * report, so that the latest state is never the one left unsent. */
static inline void service_gamepad(void)
{
    static u8 waiting;
    u8 irq = irq_disable();
    XReport report = input_buffer.pad;
    input_ready = 0;
    irq_restore(irq);
    filter_axes(report.axes, stick_resolution);
    int sent = send_xinput((const u8 *)&report, XINPUT_SIZE);
    /* Count a report that had to wait once, not on every attempt. */
    if (receiver_config.report_stats == REPORT_STATS_RUNNING && (sent || !waiting))
        count_report(sent ? REPORT_SENT : REPORT_BUSY);
    waiting = !sent;
    if (!sent) {
        input_ready = 1;
        return;
    }
    track_motion(report.axes);
}

void service_input(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    service_replies();
    if (input_ready)
        service_gamepad();
    if (clock_time_exceed(desktop_timer_tick, DESKTOP_TICK_US)) {
        desktop_timer_tick = clock_time();
        desktop_timer();
    }
}

void tick_input(void)
{
    if (input_expiry_ticks && !--input_expiry_ticks)
        last_radio_length = 0;
}

void stage_input(void)
{
    stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
}

int report_changed(const u8 *report, u8 n)
{
    return update_report_cache(&last_radio_length, report, n);
}

/* Send one changed desktop report, taking the endpoints in turn. */
static void send_changed_group(void)
{
    if (!desktop_empty(&desktop_held) && last_desktop_tick &&
        clock_time_exceed(last_desktop_tick, DESKTOP_RELEASE_US)) {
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
        if (!send_hid_slot(index))
            return;
        record_desktop(index, &desktop_input, &desktop_reported);
        desktop_dirty_mask &= ~group;
        next_desktop = (index + 1) & (DESKTOP_SLOTS - 1);
        return;
    }
}

/* The radio interrupt stages new key and mouse state in the same variables.
 * Keep it out, so that what was sent is also what gets recorded as sent. */
void desktop_timer(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    u8 irq = irq_disable();
    send_changed_group();
    irq_restore(irq);
}
