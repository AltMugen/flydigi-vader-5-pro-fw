#include "battery.h"
#include <string.h>

static struct {
    uint16_t mv;
    uint8_t enabled;
} forced;

void battery_gauge_init(BatteryGauge *gauge)
{
    if (gauge) {
        memset(gauge, 0, sizeof *gauge);
        gauge->step = 5;
    }
}

void battery_set_voltage(uint16_t mv, uint8_t enabled)
{
    forced.mv = mv;
    forced.enabled = enabled != 0;
}

uint16_t battery_voltage(uint16_t measured)
{
    return forced.enabled ? forced.mv : measured;
}

void battery_debounce_init(Debounce *button)
{
    if (button) {
        button->low = button->high = 0;
        button->value = UINT8_MAX;
    }
}
