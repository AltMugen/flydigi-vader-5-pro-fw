#include "inputs.h"
#include "battery.h"
#include "filter.h"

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

uint8_t stable_mode(void)
{
    return filters.mode;
}

uint8_t mode_changes(void)
{
    return filters.changes;
}
