#include "protocol/snapshot.h"
#include "base/ram_code.h"
#include "base/util.h"
#include "base/wire.h"
#include "display/board_pairing.h"
#include "haptics/stats.h"
#include "input/mode_switch.h"
#include "protocol/command.h"
#include "protocol/diagnostic_commands.h"
#include "protocol/dock.h"
#include "protocol/dock_serial.h"
#include "protocol/input_snapshot.h"
#include "protocol/keyboard.h"
#include "protocol/link_monitor.h"
#include "protocol/transport.h"
#include "system/pass_timing.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* The snapshots a host can read or subscribe to. RUNTIME, TRANSPORT and
 * DOCK_STATS carry their own number in a fixed byte. */
enum {
    SNAPSHOT_INPUTS = 0x10,
    SNAPSHOT_PROCESSED = 0x11,
    SNAPSHOT_LEGACY = 0x12,
    SNAPSHOT_RAW_IMU = 0x13,
    SNAPSHOT_FEEDBACK = 0x14,
    SNAPSHOT_POWER = 0x16,
    SNAPSHOT_RESERVED = 0x17,
    SNAPSHOT_DOCK = 0x1a,
    SNAPSHOT_RADIO = 0x1b,
    SNAPSHOT_RUNTIME = 0x1c,
    SNAPSHOT_TRANSPORT = 0x1d,
    SNAPSHOT_DOCK_STATS = 0x1e,
    SNAPSHOT_HAPTICS = 0x1f,
    SNAPSHOT_KEYBOARD = 0x20,
    SNAPSHOT_PASS_TIMING = 0x21 /* only with PASS_TIMING, see system/pass_timing.h */
};

/* The sizes of the snapshots that have no struct here. */
enum { HAPTICS_SNAPSHOT = 24, RESERVED_SNAPSHOT = 8 };

/* The snapshots as the host reads them. Multi-byte fields are little-endian,
 * and a counter wider than its field is cut to the field. */

typedef struct __attribute__((packed)) {
    uint8_t valid, active, power, link;
} CompanionSnapshot;

typedef struct __attribute__((packed)) {
    uint8_t buttons[4];
    uint16_t lx, ly, rx, ry, lt, rt;
    uint16_t battery_mv;
    uint8_t battery_step, battery_level, charging;
    uint8_t mode_switch, stable_mode, mode_changes;
} InputsSnapshot;
_Static_assert(sizeof(InputsSnapshot) == 24, "InputsSnapshot size");

typedef struct __attribute__((packed)) {
    int16_t sticks[4];
    uint8_t lt, rt;
    int16_t gyro[3], accel[3];
    uint8_t valid; /* PROCESSED_AXES, PROCESSED_IMU */
    uint8_t sequence;
} ProcessedSnapshot;
_Static_assert(sizeof(ProcessedSnapshot) == 24, "ProcessedSnapshot size");

enum { PROCESSED_AXES = 1, PROCESSED_IMU = 2 };

typedef struct __attribute__((packed)) {
    uint16_t sequence;
    int16_t gyro[3], accel[3];
} RawImuSnapshot;
_Static_assert(sizeof(RawImuSnapshot) == 14, "RawImuSnapshot size");

typedef struct __attribute__((packed)) {
    uint8_t percent, charging, active;
    uint8_t companion_active;
    uint8_t reboot_pending, settings_busy;
    uint8_t reserved[2];
} PowerSnapshot;
_Static_assert(sizeof(PowerSnapshot) == 8, "PowerSnapshot size");

typedef struct {
    uint8_t reserved[2];
    LegacyFeedback feedback;
    uint8_t reserved2[2];
} FeedbackSnapshot;
_Static_assert(sizeof(FeedbackSnapshot) == 8, "FeedbackSnapshot size");

typedef struct __attribute__((packed)) {
    uint8_t cable, cable_transport, active;
    uint8_t pending, accepted, bad_checksum, sent, last_received;
} DockSnapshot;
_Static_assert(sizeof(DockSnapshot) == 8, "DockSnapshot size");

/* unpaired is 1 while the link is LINK_UNPAIRED; it is the same fact as link
 * == 2, in the byte the factory image gave it. */
typedef struct __attribute__((packed)) {
    uint8_t unpaired, link, mode, transport;
    CompanionSnapshot companion;
    uint8_t pairing_code, pairing_enabled, pairing_changes, pairing_repeats;
} RadioSnapshot;
_Static_assert(sizeof(RadioSnapshot) == 12, "RadioSnapshot size");

typedef struct __attribute__((packed)) {
    CompanionSnapshot companion;
    uint8_t send_depth[2], send_capacity[2];
    uint8_t cable, dock_active;
    uint8_t unused; /* zero; the factory image reads it from an empty function */
    uint8_t rx_depth;
    uint16_t display_sent, display_received, display_errors;
    uint16_t spare_sent, spare_received;
    uint8_t monitor_flags;
    uint8_t id;
} RuntimeSnapshot;
_Static_assert(sizeof(RuntimeSnapshot) == 24, "RuntimeSnapshot size");

typedef struct __attribute__((packed)) {
    uint8_t rx_depth, tx_depth, priority_depth;
    uint8_t id;
    uint16_t received, accepted, bad_checksum, bad_size, full, consumed;
    uint16_t queued, dropped, priority_queued;
    uint8_t priority_dropped, sent;
} TransportSnapshot;
_Static_assert(sizeof(TransportSnapshot) == 24, "TransportSnapshot size");

typedef struct __attribute__((packed)) {
    uint8_t cable, active, pending;
    uint8_t id;
    uint16_t sent, received, accepted, busy, bad_length, bad_checksum;
    uint16_t handled, status, colors;
    uint8_t last_received, last_sent;
} DockStatsSnapshot;
_Static_assert(sizeof(DockStatsSnapshot) == 24, "DockStatsSnapshot size");

enum { SUBSCRIPTIONS = 4 };

typedef struct {
    bool active;
    uint8_t group, period, elapsed;
    bool valid; /* previous holds a snapshot that was sent */
    uint8_t size, previous[MAX_REPLY];
} Subscription;

static struct {
    Subscription subscriptions[SUBSCRIPTIONS];
    uint8_t next; /* where poll_snapshots() starts its search */
    /* Counted up each time the snapshot is read. */
    uint16_t imu_sequence;
    uint8_t processed_sequence;
} state;

static CompanionSnapshot companion_snapshot(const Inputs *inputs)
{
    CompanionSnapshot s = {0};
    if (inputs) {
        s.valid = inputs->companion.valid;
        s.active = inputs->companion.active;
        s.power = inputs->companion.power;
        s.link = inputs->companion.link;
    }
    return s;
}

static uint8_t read_haptics(uint8_t *out, uint8_t capacity)
{
    if (capacity < HAPTICS_SNAPSHOT)
        return 0;
    return haptics_report(out);
}

static uint8_t read_raw_imu(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    RawImuSnapshot s = {0};
    if (capacity < sizeof s || !in)
        return 0;
    s.sequence = state.imu_sequence++;
    memcpy(s.gyro, in->raw.gyro, sizeof s.gyro);
    memcpy(s.accel, in->raw.accel, sizeof s.accel);
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_runtime(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    const MonitorReport *monitor = monitor_report();
    RuntimeSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    TransportStats stats;
    transport_stats(&stats);
    s.companion = companion_snapshot(in);
    s.send_depth[0] = send_depth(false);
    s.send_depth[1] = send_depth(true);
    s.send_capacity[0] = send_capacity(false);
    s.send_capacity[1] = send_capacity(true);
    s.cable = device_status()->cable;
    s.dock_active = dock_active();
    s.rx_depth = stats.rx_depth;
    if (monitor) {
        s.display_sent = monitor->channels[MONITOR_DISPLAY].sent;
        s.display_received = monitor->channels[MONITOR_DISPLAY].received;
        s.display_errors = monitor->channels[MONITOR_DISPLAY].errors;
        s.spare_sent = monitor->channels[MONITOR_SPARE].sent;
        s.spare_received = monitor->channels[MONITOR_SPARE].received;
        s.monitor_flags = monitor->flags;
    }
    s.id = SNAPSHOT_RUNTIME;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_radio(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    RadioSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    s.unpaired = device_status()->link == LINK_UNPAIRED;
    s.link = device_status()->link;
    s.mode = device_status()->mode;
    s.transport = device_status()->transport;
    s.companion = companion_snapshot(in);
    s.pairing_code = pairing_code();
    s.pairing_enabled = pairing_enabled();
    s.pairing_changes = pairing_changes();
    s.pairing_repeats = pairing_repeats();
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_power(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    PowerSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    s.percent = device_status()->percent;
    s.charging = device_status()->charging;
    s.active = device_status()->active;
    s.companion_active = in ? in->companion.active : 0xff;
    s.reboot_pending = reboot_pending();
    s.settings_busy = settings_busy() != 0;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_processed(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = reported_inputs();
    ProcessedSnapshot s = {0};
    if (capacity < sizeof s || !in)
        return 0;
    const Controls *c = &in->controls;
    memcpy(s.sticks, c->sticks, sizeof s.sticks);
    s.lt = c->lt;
    s.rt = c->rt;
    memcpy(s.gyro, c->gyro, sizeof s.gyro);
    memcpy(s.accel, c->accel, sizeof s.accel);
    s.valid = (c->axes_valid ? PROCESSED_AXES : 0) | (c->imu_valid ? PROCESSED_IMU : 0);
    s.sequence = state.processed_sequence++;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_inputs(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    InputsSnapshot s = {0};
    if (capacity < sizeof s || !in)
        return 0;
    memcpy(s.buttons, in->controls.buttons.bytes, sizeof s.buttons);
    s.lx = in->raw.axes.lx;
    s.ly = in->raw.axes.ly;
    s.rx = in->raw.axes.rx;
    s.ry = in->raw.axes.ry;
    s.lt = in->raw.axes.lt;
    s.rt = in->raw.axes.rt;
    s.battery_mv = in->battery.mv;
    s.battery_step = in->battery.step;
    s.battery_level = in->battery.level;
    s.charging = device_status()->charging;
    s.mode_switch = in->switches.mode;
    s.stable_mode = stable_mode();
    s.mode_changes = mode_changes();
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_reserved(uint8_t *out, uint8_t capacity)
{
    if (capacity < RESERVED_SNAPSHOT)
        return 0;
    memset(out, 0, RESERVED_SNAPSHOT);
    return RESERVED_SNAPSHOT;
}

static uint8_t read_dock_stats(uint8_t *out, uint8_t capacity)
{
    DockStatsSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    DockStats stats;
    dock_stats(&stats);
    s.cable = device_status()->cable;
    s.active = dock_active();
    s.pending = stats.pending;
    s.id = SNAPSHOT_DOCK_STATS;
    s.sent = stats.sent;
    s.received = stats.received;
    s.accepted = stats.accepted;
    s.busy = stats.busy;
    s.bad_length = stats.bad_length;
    s.bad_checksum = stats.bad_checksum;
    s.handled = stats.handled;
    s.status = stats.status;
    s.colors = stats.colors;
    s.last_received = stats.last_received;
    s.last_sent = stats.last_sent;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_dock(uint8_t *out, uint8_t capacity)
{
    DockSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    DockStats stats;
    dock_stats(&stats);
    s.cable_transport = device_status()->transport == TRANSPORT_CABLE;
    s.cable = device_status()->cable;
    s.active = dock_active();
    s.pending = stats.pending;
    s.accepted = stats.accepted;
    s.bad_checksum = stats.bad_checksum;
    s.sent = stats.sent;
    s.last_received = stats.last_received;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_transport(uint8_t *out, uint8_t capacity)
{
    TransportSnapshot s = {0};
    if (capacity < sizeof s)
        return 0;
    TransportStats stats;
    transport_stats(&stats);
    s.rx_depth = stats.rx_depth;
    s.tx_depth = stats.tx_depth;
    s.priority_depth = stats.priority_depth;
    s.id = SNAPSHOT_TRANSPORT;
    s.received = stats.received;
    s.accepted = stats.accepted;
    s.bad_checksum = stats.bad_checksum;
    s.bad_size = stats.bad_size;
    s.full = stats.full;
    s.consumed = stats.consumed;
    s.queued = stats.queued;
    s.dropped = stats.dropped;
    s.priority_queued = stats.priority_queued;
    s.priority_dropped = stats.priority_dropped;
    s.sent = stats.sent;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

/* The motor feedback of the legacy reports, between two reserved pairs. */
static uint8_t read_feedback(uint8_t *out, uint8_t capacity)
{
    FeedbackSnapshot s = {.feedback = legacy_reports()->feedback};
    if (capacity < sizeof s)
        return 0;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}

static uint8_t read_legacy(uint8_t *out, uint8_t capacity)
{
    if (capacity < sizeof(LegacyReports))
        return 0;
    memcpy(out, legacy_reports(), sizeof(LegacyReports));
    return sizeof(LegacyReports);
}

typedef uint8_t Snapshot(uint8_t *out, uint8_t capacity);

typedef struct {
    uint8_t id;
    Snapshot *run;
} SnapshotGroup;

static const SnapshotGroup snapshots[] = {
    {SNAPSHOT_INPUTS, read_inputs},       {SNAPSHOT_PROCESSED, read_processed},
    {SNAPSHOT_LEGACY, read_legacy},       {SNAPSHOT_RAW_IMU, read_raw_imu},
    {SNAPSHOT_FEEDBACK, read_feedback},   {SNAPSHOT_POWER, read_power},
    {SNAPSHOT_RESERVED, read_reserved},   {SNAPSHOT_DOCK, read_dock},
    {SNAPSHOT_RADIO, read_radio},         {SNAPSHOT_RUNTIME, read_runtime},
    {SNAPSHOT_TRANSPORT, read_transport}, {SNAPSHOT_DOCK_STATS, read_dock_stats},
    {SNAPSHOT_HAPTICS, read_haptics},     {SNAPSHOT_KEYBOARD, keyboard_report},
};

static Snapshot *find_snapshot(uint8_t group)
{
    for (unsigned i = 0; i < ARRAY_SIZE(snapshots); ++i)
        if (snapshots[i].id == group)
            return snapshots[i].run;
    return NULL;
}

DiagnosticStatus snapshot(uint8_t group, const uint8_t *data, uint8_t size, uint8_t *out,
                          uint8_t capacity, uint8_t *written)
{
    if (!out || !written)
        return DIAGNOSTIC_INVALID;
    *written = 0;
#ifdef PASS_TIMING
    /* Takes arguments, so it is not in the table, and cannot be subscribed to. */
    if (group == SNAPSHOT_PASS_TIMING) {
        *written = pass_timing_report(data, size, out, capacity);
        return *written ? DIAGNOSTIC_OK : DIAGNOSTIC_INVALID;
    }
#endif
    Snapshot *read = find_snapshot(group);
    if (!read)
        return DIAGNOSTIC_UNKNOWN;
    uint8_t n = read(out, capacity);
    if (!n)
        return DIAGNOSTIC_NOT_READY;
    *written = n;
    return DIAGNOSTIC_OK;
}

DiagnosticStatus subscribe(uint8_t group, uint8_t period, bool enabled)
{
    if (!find_snapshot(group))
        return DIAGNOSTIC_UNKNOWN;
    if (!period)
        period = 1;
    int i = 0;
    int free_slot = -1;
    for (; i < SUBSCRIPTIONS; ++i) {
        Subscription *s = &state.subscriptions[i];
        if (s->active && s->group == group) {
            if (!enabled) {
                s->active = false;
                s->valid = false;
                s->size = 0;
            } else {
                s->period = period;
            }
            return DIAGNOSTIC_OK;
        }
        if (!s->active && free_slot < 0)
            free_slot = i;
    }
    if (!enabled)
        return DIAGNOSTIC_OK;
    if (free_slot < 0)
        return DIAGNOSTIC_NOT_READY;

    Subscription *s = &state.subscriptions[free_slot];
    s->active = true;
    s->group = group;
    s->period = period;
    s->elapsed = 0;
    s->valid = false;
    s->size = 0;
    memset(s->previous, 0, sizeof s->previous);
    return DIAGNOSTIC_OK;
}

static void age_subscriptions(void)
{
    for (uint8_t i = 0; i < SUBSCRIPTIONS; ++i) {
        Subscription *s = &state.subscriptions[i];
        if (s->active && s->elapsed < s->period)
            ++s->elapsed;
    }
}

/* Keeps the snapshot if it is not the one that was sent last. */
static bool take_change(Subscription *s, const uint8_t *data, uint8_t size)
{
    if (s->valid && s->size == size && memcmp(s->previous, data, size) == 0)
        return false;
    s->valid = true;
    s->size = size;
    memcpy(s->previous, data, size);
    return true;
}

/* Sends at most one subscribed snapshot a pass, and only one that changed.
 * The search starts after the subscription served last, so that a busy one
 * does not starve the others. */
RAM_CODE uint8_t poll_snapshots(uint8_t *frame, uint8_t capacity)
{
    if (capacity < REPORT_SIZE)
        return 0;
    age_subscriptions();

    for (uint8_t i = 0; i < SUBSCRIPTIONS; ++i) {
        uint8_t index = (state.next + i) % SUBSCRIPTIONS;
        Subscription *s = &state.subscriptions[index];
        if (!s->active || s->elapsed < s->period)
            continue;

        Snapshot *read = find_snapshot(s->group);
        if (!read) {
            s->active = false;
            return 0;
        }
        struct {
            uint8_t group, data[MAX_REPLY];
        } payload = {.group = s->group};
        uint8_t size = read(payload.data, sizeof payload.data);
        if (!size)
            return 0;

        bool changed = take_change(s, payload.data, size);
        s->elapsed = 0;
        state.next = (index + 1) % SUBSCRIPTIONS;
        if (!changed)
            return 0;
        legacy_frame(frame, CMD_SNAPSHOT, &payload, sizeof payload.group + size);
        return REPORT_SIZE;
    }
    return 0;
}
