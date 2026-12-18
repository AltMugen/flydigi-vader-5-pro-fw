#include "inputs.h"
#include "battery.h"
#include "filter.h"
#include "driver/delay.h"
#include "protocol/companion.h"
#include "system/events.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>

static struct {
    uint32_t sequence;
    AxisFilter axes;
    Debounce button;
    uint8_t candidate, repeats, mode, changes;
    uint8_t last_link, last_power;
    BatteryGauge gauge;
    uint8_t last_level;
    uint32_t last_sample;
    uint16_t override_mv;
    uint8_t override_enabled, override_pending;
} filters;

void input_filters_init(void)
{
    axis_filter_init(&filters.axes);
    battery_debounce_init(&filters.button);
    battery_gauge_init(&filters.gauge);
    filters.last_link = UINT8_MAX;
    filters.last_power = UINT8_MAX;
    filters.last_level = UINT8_MAX;
    filters.candidate = 0;
    filters.repeats = 0;
    filters.mode = UINT8_MAX;
    filters.changes = 0;
    filters.override_pending = 0;
    filters.override_enabled = 0;
    filters.override_mv = 0;
}

void override_battery(uint16_t mv, uint8_t enabled)
{
    filters.override_mv = mv;
    filters.override_enabled = enabled != 0;
    filters.override_pending = 1;
}

static void smooth_axes(Inputs *inputs)
{
    int32_t raw[6] = {
        inputs->axes.ly, inputs->axes.lx, inputs->axes.ry,
        inputs->axes.rx, inputs->axes.lt, inputs->axes.rt
    };
    uint32_t values[6];
    filter_axes(raw, &filters.axes, values);
    inputs->axes.ly = values[0];
    inputs->axes.lx = values[1];
    inputs->axes.ry = values[2];
    inputs->axes.rx = values[3];
    inputs->axes.lt = values[4];
    inputs->axes.rt = values[5];
    inputs->axes_valid = 1;
}

static void update_companion(const CompanionInput *status)
{
    if (status->valid) {
        uint8_t power = status->power != 0;
        if (filters.last_power != power) {
            filters.last_power = power;
            LinkState link = *link_state();
            link.battery_low = power;
            update_record(0x80, &link, sizeof link, 0);
            status_battery_low(power);
            record_event(8, 0, 0);
        }
    }
    if (status->valid)
        companion_status(status->charging, status->power, status->link);
}

static void update_battery(Inputs *inputs)
{
    uint32_t now = ticks();
    if (now - filters.last_sample >= 1000) {
        filters.last_sample = now;
        uint16_t mv = battery_voltage(battery_read_mv());
        uint8_t level = battery_bars(&filters.gauge, mv, link_state()->battery_low);
        inputs->battery_mv = mv;
        inputs->battery_step = filters.gauge.step;
        inputs->battery_level = level;
        inputs->battery_valid = 1;
        status_battery_level(1);
        if (filters.last_level != level) {
            filters.last_level = level;
            LinkState link = *link_state();
            link.percent = level;
            update_record(0x80, &link, sizeof link, 0);
            status_percent(level);
            record_event(8, 0, 0);
        }
    } else {
        inputs->battery_level = link_state()->percent;
        inputs->battery_valid = filters.gauge.count != 0;
    }
}

static void notify_switch(uint8_t mode)
{
    uint8_t current = link_state()->mode;
    int target = current;

    switch (mode) {
    case 1: target = 1; break;
    case 2: target = current == 6 ? 6 : 2; break;
    case 3: target = 5; break;
    }

    /* The first stable reading initializes the switch without announcing a change. */
    uint8_t previous = filters.mode;
    filters.mode = mode;
    if (previous != UINT8_MAX) {
        ++filters.changes;
        notify_mode_change(target, previous, mode);
    }
}

static bool debounce_mode(void)
{
    if (filters.repeats < 8)
        return ++filters.repeats == 8;
    return true;
}

static void update_mode(uint8_t mode)
{
    if (mode) {
        if (filters.candidate != mode) {
            filters.candidate = mode;
            filters.repeats = 1;
        } else if (!debounce_mode()) {
            return;
        }

        if (filters.repeats >= 8 && filters.mode != mode)
            notify_switch(mode);
    }
}

void process_inputs(Inputs *inputs)
{
    if (filters.override_pending) {
        filters.override_pending = 0;
        battery_set_voltage(filters.override_mv, filters.override_enabled);
    }
    smooth_axes(inputs);
    update_companion(&inputs->companion);
    update_mode(inputs->switches.mode);
    update_battery(inputs);
    inputs->sequence = ++filters.sequence;
}

uint8_t stable_mode(void)
{
    return filters.mode;
}

uint8_t mode_changes(void)
{
    return filters.changes;
}
