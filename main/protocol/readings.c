#include "diagnostics.h"
#include "keyboard.h"
#include "legacy.h"
#include "dock.h"
#include "driver/monitor.h"
#include "system/status.h"
#include <string.h>

uint8_t haptics_report(uint8_t *out);
uint8_t pairing_code(void);
uint8_t pairing_enabled(void);
uint8_t pairing_changes(void);
uint8_t pairing_repeats(void);
uint8_t reboot_pending(void);
uint8_t settings_busy(void);
uint8_t storage_status(void);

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
        out[1] = inputs->companion.charging;
        out[2] = inputs->companion.power;
        out[3] = inputs->companion.link;
    }
}

uint8_t read_keyboard(uint8_t *out, uint8_t capacity)
{
    return keyboard_report(out, capacity);
}

uint8_t read_haptics(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    return haptics_report(out);
}

uint8_t read_raw_imu(uint8_t *out, uint8_t capacity)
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

uint8_t read_runtime(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    const MonitorReport *monitor = monitor_report();
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    TransportStats stats;
    link_stats(&stats);
    companion_status_bytes(out, in);
    out[4] = send_depth(0);
    out[5] = send_depth(1);
    out[6] = send_capacity(0);
    out[7] = send_capacity(1);
    out[8] = link_state()->cable;
    out[9] = dock_active();
    out[10] = storage_status();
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

uint8_t read_radio(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 12)
        return 0;
    memset(out, 0, 12);
    out[0] = link_state()->link == 2;
    out[1] = link_state()->link;
    out[2] = link_state()->mode;
    out[3] = link_state()->transport;
    companion_status_bytes(out + 4, in);
    out[8] = pairing_code();
    out[9] = pairing_enabled();
    out[10] = pairing_changes();
    out[11] = pairing_repeats();
    return 12;
}

uint8_t read_power(uint8_t *out, uint8_t capacity)
{
    const Inputs *in = latest_inputs();
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    out[0] = link_state()->percent;
    out[1] = link_state()->battery_low;
    out[2] = link_state()->charging;
    out[3] = in ? in->companion.charging : 0xff;
    out[4] = reboot_pending();
    out[5] = settings_busy() != 0;
    return 8;
}

uint8_t read_processed(uint8_t *out, uint8_t capacity)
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

uint8_t read_inputs(uint8_t *out, uint8_t capacity)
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
    out[20] = link_state()->battery_low;
    out[21] = in->switches.mode;
    out[22] = stable_mode();
    out[23] = mode_changes();
    return 24;
}

uint8_t read_reserved(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    return 8;
}

uint8_t read_dock_stats(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    DockStats stats;
    dock_stats(&stats);
    out[0] = link_state()->cable;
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

uint8_t read_dock(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    DockStats stats;
    dock_stats(&stats);
    out[0] = 0;
    out[1] = link_state()->transport == 0;
    out[0] = link_state()->cable;
    out[2] = dock_active();
    out[3] = stats.pending;
    out[4] = stats.accepted;
    out[5] = stats.bad_checksum;
    out[6] = stats.sent;
    out[7] = stats.last_received;
    return 8;
}

uint8_t read_transport(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    TransportStats stats;
    link_stats(&stats);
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

uint8_t read_feedback(uint8_t *out, uint8_t capacity)
{
    if (capacity < 8)
        return 0;
    memset(out, 0, 8);
    read_legacy_feedback(out + 2, 4);
    return 8;
}

uint8_t read_legacy(uint8_t *out, uint8_t capacity)
{
    if (capacity < 24)
        return 0;
    memset(out, 0, 24);
    read_legacy_controls(out, 12);
    read_legacy_feedback(out + 12, 4);
    read_legacy_keyboard(out + 16, 8);
    return 24;
}
