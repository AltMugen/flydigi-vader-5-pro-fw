#include "input/process.h"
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

void override_battery(uint16_t mv, uint8_t enabled)
{
    filters.override_mv = mv;
    filters.override_enabled = enabled != 0;
    filters.override_pending = true;
}

void smooth_inputs(Inputs *inputs)
{
    if (filters.override_pending) {
        filters.override_pending = false;
        battery_set_voltage(filters.override_mv, filters.override_enabled);
    }
    int32_t raw[6] = {inputs->axes.ly, inputs->axes.lx, inputs->axes.ry,
                      inputs->axes.rx, inputs->axes.lt, inputs->axes.rt};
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

bool sample_battery(Inputs *inputs, uint32_t now, bool charging, uint8_t percent, bool *changed)
{
    *changed = false;
    if (now - filters.last_sample < 1000) {
        inputs->battery_level = percent;
        inputs->battery_valid = filters.gauge.count != 0;
        return false;
    }
    filters.last_sample = now;
    uint16_t mv = battery_voltage(read_battery());
    uint8_t level = battery_bars(&filters.gauge, mv, charging);
    inputs->battery_mv = mv;
    inputs->battery_step = filters.gauge.step;
    inputs->battery_level = level;
    inputs->battery_valid = 1;
    if (filters.last_level != level) {
        filters.last_level = level;
        *changed = true;
    }
    return true;
}

void count_inputs(Inputs *inputs)
{
    inputs->sequence = ++filters.sequence;
}
