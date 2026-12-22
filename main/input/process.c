#include "input/process.h"
#include "base/ram_code.h"
#include "base/sampling.h"
#include "input/axis_smoothing.h"
#include "input/battery.h"
#include "input/mode_switch.h"

static struct {
    uint32_t sequence;
    AxisFilter axes;
    BatteryGauge gauge;
    uint8_t last_level;
    uint32_t last_sample;
    uint16_t override_mv;
    bool override_enabled, override_pending;
} filters;

void input_filters_init(void)
{
    axis_filter_init(&filters.axes);
    battery_gauge_init(&filters.gauge);
    filters.last_level = UINT8_MAX;
    switch_debounce_init();
    filters.override_pending = false;
    filters.override_enabled = false;
    filters.override_mv = 0;
}

void override_battery(uint16_t mv, bool enabled)
{
    filters.override_mv = mv;
    filters.override_enabled = enabled;
    filters.override_pending = true;
}

RAM_CODE void smooth_axes(RawAxes *axes)
{
    int32_t raw[6] = {axes->ly, axes->lx, axes->ry, axes->rx, axes->lt, axes->rt};
    uint32_t values[6];
    filter_axes(raw, &filters.axes, values);
    axes->ly = values[0];
    axes->lx = values[1];
    axes->ry = values[2];
    axes->rx = values[3];
    axes->lt = values[4];
    axes->rt = values[5];
}

RAM_CODE bool sample_battery(BatteryReading *reading, uint32_t now, bool charging, uint8_t percent,
                             bool *changed)
{
    if (filters.override_pending) {
        filters.override_pending = false;
        battery_set_voltage(filters.override_mv, filters.override_enabled);
    }
    *changed = false;
    if (now - filters.last_sample < 1000) {
        reading->level = percent;
        reading->valid = filters.gauge.count != 0;
        return false;
    }
    filters.last_sample = now;
    uint16_t mv = battery_voltage(read_battery());
    uint8_t level = battery_bars(&filters.gauge, mv, charging);
    reading->mv = mv;
    reading->step = filters.gauge.step;
    reading->level = level;
    reading->valid = 1;
    if (filters.last_level != level) {
        filters.last_level = level;
        *changed = true;
    }
    return true;
}

uint8_t count_sample(void)
{
    return (uint8_t)++filters.sequence;
}
