#include "command.h"
#include "diagnostics.h"
#include "dock.h"
#include "keyboard.h"
#include "legacy.h"
#include "transport.h"
#include "wake.h"
#include "driver/monitor.h"
#include "haptics/stats.h"
#include "display/display.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stddef.h>
#include <string.h>

enum { SUBSCRIPTIONS = 4 };

typedef struct {
    uint8_t active, group, period, elapsed;
    uint8_t valid, size, previous[MAX_REPLY];
} Subscription;

static Subscription subscriptions[SUBSCRIPTIONS];
static uint8_t next;

static uint16_t imu_sequence;
static uint8_t processed_sequence;

static void axis(uint8_t *out, const int16_t *sample)
{
    out[0] = *sample;
    out[1] = (uint16_t)*sample >> 8;
}

static void analog(uint8_t *out, const uint16_t *sample)
{
    out[0] = *sample;
    out[1] = *sample >> 8;
}

static void counter(uint8_t *out, uint16_t value)
{
    out[0] = value;
    out[1] = value >> 8;
}

static void companion_status_bytes(uint8_t *out, const Inputs *inputs)
{
    if (inputs) {
        out[0] = inputs->companion.valid;
        out[1] = inputs->companion.active;
        out[2] = inputs->companion.power;
        out[3] = inputs->companion.link;
    }
}

static uint8_t read_keyboard(uint8_t *out, uint8_t capacity)
{
    return keyboard_report(out, capacity);
}

static uint8_t read_haptics(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    return haptics_report(out);
}

static uint8_t read_raw_imu(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 14 || !in)
        return 0;
    counter(out, imu_sequence);
    ++imu_sequence;
    axis(out + 2, &in->gyro[0]);
    axis(out + 4, &in->gyro[1]);
    axis(out + 6, &in->gyro[2]);
    axis(out + 8, &in->accel[0]);
    axis(out + 10, &in->accel[1]);
    axis(out + 12, &in->accel[2]);
    return 14;
}

static uint8_t read_runtime(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    const MonitorReport *monitor = monitor_report();
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    TransportStats stats;
    transport_stats(&stats);
    companion_status_bytes(out, in);
    out[4] = send_depth(0);
    out[5] = send_depth(1);
    out[6] = send_capacity(0);
    out[7] = send_capacity(1);
    out[8] = device_status()->cable;
    out[9] = dock_active();
    out[10] = peripheral_status();
    out[11] = stats.rx_depth;
    if (monitor) {
        counter(out + 12, monitor->channels[0].sent);
        counter(out + 14, monitor->channels[0].received);
        counter(out + 16, monitor->channels[0].errors);
        counter(out + 18, monitor->channels[2].sent);
        counter(out + 20, monitor->channels[2].received);
        out[22] = monitor->flags;
    }
    out[23] = 0x1c;
    return 24;
}

static uint8_t read_radio(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 12)
        return 0;
    memset(out, 0, 12);
    out[0] = device_status()->link == LINK_UNSYNCED;
    out[1] = device_status()->link;
    out[2] = device_status()->mode;
    out[3] = device_status()->transport;
    companion_status_bytes(out + 4, in);
    out[8] = pairing_code();
    out[9] = pairing_enabled();
    out[10] = pairing_changes();
    out[11] = pairing_repeats();
    return 12;
}

static uint8_t read_power(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    out[0] = device_status()->percent;
    out[1] = device_status()->charging;
    out[2] = device_status()->active;
    out[3] = in ? in->companion.active : 0xff;
    out[4] = reboot_pending();
    out[5] = settings_busy() != 0;
    return 8;
}

static uint8_t read_processed(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = reported_inputs();
    if (capacity < 24 || !in)
        return 0;
    const Controls *c = &in->controls;
    axis(out, &c->sticks[0]);
    axis(out + 2, &c->sticks[1]);
    axis(out + 4, &c->sticks[2]);
    axis(out + 6, &c->sticks[3]);
    out[8] = c->lt;
    out[9] = c->rt;
    axis(out + 10, &c->gyro[0]);
    axis(out + 12, &c->gyro[1]);
    axis(out + 14, &c->gyro[2]);
    axis(out + 16, &c->accel[0]);
    axis(out + 18, &c->accel[1]);
    axis(out + 20, &c->accel[2]);
    out[22] = (c->axes_valid ? 1 : 0) | (c->imu_valid ? 2 : 0);
    out[23] = processed_sequence++;
    return 24;
}

static uint8_t read_inputs(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 24 || !in)
        return 0;
    out[0] = in->controls.buttons.bytes[0];
    out[1] = in->controls.buttons.bytes[1];
    out[2] = in->controls.buttons.bytes[2];
    out[3] = in->controls.buttons.bytes[3];
    analog(out + 4, &in->axes.lx);
    analog(out + 6, &in->axes.ly);
    analog(out + 8, &in->axes.rx);
    analog(out + 10, &in->axes.ry);
    analog(out + 12, &in->axes.lt);
    analog(out + 14, &in->axes.rt);
    analog(out + 16, &in->battery_mv);
    out[18] = in->battery_step;
    out[19] = in->battery_level;
    out[20] = device_status()->charging;
    out[21] = in->switches.mode;
    out[22] = stable_mode();
    out[23] = mode_changes();
    return 24;
}

static uint8_t read_reserved(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    return 8;
}

static uint8_t read_dock_stats(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    DockStats stats;
    dock_stats(&stats);
    out[0] = device_status()->cable;
    out[1] = dock_active();
    out[2] = stats.pending;
    out[3] = 0x1e;
    counter(out + 4, stats.sent);
    counter(out + 6, stats.received);
    counter(out + 8, stats.accepted);
    counter(out + 10, stats.busy);
    counter(out + 12, stats.bad_length);
    counter(out + 14, stats.bad_checksum);
    counter(out + 16, stats.handled);
    counter(out + 18, stats.status);
    counter(out + 20, stats.colors);
    out[22] = stats.last_received;
    out[23] = stats.last_sent;
    return 24;
}

static uint8_t read_dock(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    DockStats stats;
    dock_stats(&stats);
    out[0] = 0;
    out[1] = device_status()->transport == TRANSPORT_CABLE;
    out[0] = device_status()->cable;
    out[2] = dock_active();
    out[3] = stats.pending;
    out[4] = stats.accepted;
    out[5] = stats.bad_checksum;
    out[6] = stats.sent;
    out[7] = stats.last_received;
    return 8;
}

static uint8_t read_transport(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    TransportStats stats;
    transport_stats(&stats);
    out[0] = stats.rx_depth;
    out[1] = stats.tx_depth;
    out[2] = stats.priority_depth;
    out[3] = 0x1d;
    counter(out + 4, stats.received);
    counter(out + 6, stats.accepted);
    counter(out + 8, stats.bad_checksum);
    counter(out + 10, stats.bad_size);
    counter(out + 12, stats.full);
    counter(out + 14, stats.consumed);
    counter(out + 16, stats.queued);
    counter(out + 18, stats.dropped);
    counter(out + 20, stats.priority_queued);
    out[22] = stats.priority_dropped;
    out[23] = stats.sent;
    return 24;
}

static uint8_t read_feedback(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    read_legacy_feedback(out + 2, 4);
    return 8;
}

static uint8_t read_legacy(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    read_legacy_controls(out, 12);
    read_legacy_feedback(out + 12, 4);
    read_legacy_keyboard(out + 16, 8);
    return 24;
}

typedef uint8_t Snapshot(uint8_t *out, uint8_t capacity);

typedef struct {
    uint8_t id;
    Snapshot *run;
} SnapshotGroup;

static const SnapshotGroup snapshots[] = {
    {0x10, read_inputs},   {0x11, read_processed}, {0x12, read_legacy},
    {0x13, read_raw_imu},  {0x14, read_feedback},  {0x16, read_power},
    {0x17, read_reserved}, {0x1a, read_dock},      {0x1b, read_radio},
    {0x1c, read_runtime},  {0x1d, read_transport}, {0x1e, read_dock_stats},
    {0x1f, read_haptics},  {0x20, read_keyboard},  {0, NULL},
};

uint8_t snapshot(uint8_t group, const uint8_t *data, uint8_t size, uint8_t *out, uint8_t capacity,
                 uint8_t *written)
{
    if (!out || !written)
        return DIAGNOSTIC_INVALID;
    *written = 0;
    for (unsigned i = 0; snapshots[i].run; i++) {
        if (snapshots[i].id == group) {
            uint8_t n = snapshots[i].run(out, capacity);
            if (!n)
                return DIAGNOSTIC_NOT_READY;
            *written = n;
            return 0;
        }
    }
    return DIAGNOSTIC_UNKNOWN;
}

static Snapshot *find_snapshot(uint8_t group)
{
    for (unsigned i = 0; snapshots[i].run; ++i)
        if (snapshots[i].id == group)
            return snapshots[i].run;
    return NULL;
}

uint8_t subscribe(uint8_t group, uint8_t period, uint8_t enabled)
{
    if (!find_snapshot(group))
        return DIAGNOSTIC_UNKNOWN;
    if (!period)
        period = 1;
    int i = 0;
    int free_slot = -1;
    for (; i < SUBSCRIPTIONS; ++i) {
        Subscription *s = &subscriptions[i];
        if (s->active && s->group == group) {
            if (!enabled) {
                s->active = 0;
                s->valid = 0;
                s->size = 0;
            } else {
                s->period = period;
            }
            return 0;
        }
        if (!s->active && free_slot < 0)
            free_slot = i;
    }
    if (!enabled)
        return 0;
    if (free_slot < 0)
        return DIAGNOSTIC_NOT_READY;

    Subscription *s = &subscriptions[free_slot];
    s->active = 1;
    s->group = group;
    s->period = period;
    s->elapsed = 0;
    s->valid = 0;
    s->size = 0;
    memset(s->previous, 0, sizeof s->previous);
    return 0;
}

static int check_frame_buffer(const uint8_t *frame, uint8_t capacity)
{
    if (!frame || capacity < REPORT_SIZE)
        return -1;
    return 0;
}

uint8_t poll_snapshots(uint8_t *frame, uint8_t capacity)
{
    if (check_frame_buffer(frame, capacity) < 0)
        return 0;
    for (uint8_t i = 0; i < SUBSCRIPTIONS; ++i) {
        Subscription *s = &subscriptions[i];
        if (s->active && s->elapsed < s->period)
            ++s->elapsed;
    }

    for (uint8_t i = 0; i < SUBSCRIPTIONS; ++i) {
        uint8_t index = (next + i) % SUBSCRIPTIONS;
        Subscription *s = &subscriptions[index];
        if (s->active && s->elapsed >= s->period) {
            uint8_t payload[MAX_REQUEST];
            payload[0] = s->group;
            Snapshot *read = find_snapshot(s->group);
            if (!read) {
                s->active = 0;
                return 0;
            }
            uint8_t size = read(payload + 1, MAX_REPLY);
            if (!size)
                return 0;
            uint8_t length = size + 1;

            int changed =
                !s->valid || s->size != size || memcmp(s->previous, payload + 1, size) != 0;
            if (changed) {
                s->valid = 1;
                s->size = size;
                memcpy(s->previous, payload + 1, size);
                s->elapsed = 0;
                next = (index + 1) % SUBSCRIPTIONS;
                legacy_frame(frame, CMD_SNAPSHOT, payload, length);
                return REPORT_SIZE;
            }
            next = (index + 1) % SUBSCRIPTIONS;
            s->elapsed = 0;
            return 0;
        }
    }
    return 0;
}

/* Both optional diagnostic groups implement only the empty status reply. */
static uint8_t empty_status(uint8_t op, uint8_t *out, uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op != 0x10)
        return DIAGNOSTIC_UNKNOWN;
    if (capacity < 8)
        return DIAGNOSTIC_NOT_READY;
    memset(out, 0, 8);
    *written = 8;
    return 0;
}

uint8_t read_group8(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                    uint8_t capacity, uint8_t *written)
{
    return empty_status(op, out, capacity, written);
}

uint8_t read_group9(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                    uint8_t capacity, uint8_t *written)
{
    return empty_status(op, out, capacity, written);
}
