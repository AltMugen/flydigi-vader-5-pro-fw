#include "battery.h"
#include <string.h>

/* Battery thresholds in millivolts for 0 through 100 percent. */
const uint16_t discharging_mv[11] = {
    3116, 3193, 3253, 3287, 3322, 3383, 3476, 3528, 3594, 3646, 3800,
};

const uint16_t charging_mv[11] = {
    3200, 3375, 3419, 3444, 3485, 3546, 3613, 3663, 3723, 3749, 3800,
};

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

static inline uint8_t bars(uint8_t step)
{
    if (!step)
        return 0;
    if (step <= 2)
        return 1;
    if (step <= 4)
        return 2;
    if (step <= 6)
        return 3;
    if (step <= 8)
        return 4;
    return 5;
}

static uint8_t pick_step(const BatteryGauge *gauge, uint16_t average, uint8_t charging)
{
    const uint16_t *curve = charging ? charging_mv : discharging_mv;
    uint8_t previous = gauge->step;
    uint8_t step = 10;

    /* Allow 5 mV above each threshold before moving up a step. */
    for (uint8_t i = 0; i <= 10; ++i) {
        uint16_t threshold = curve[i];
        if (i > previous) {
            threshold += 5;
        } else if (i == previous) {
            if (average > threshold)
                threshold += 5;
            else {
                step = previous;
                break;
            }
        }
        if (average <= threshold) {
            step = i;
            break;
        }
    }
    return step;
}

uint8_t battery_bars(BatteryGauge *gauge, uint16_t mv, uint8_t charging)
{
    gauge->samples[gauge->cursor] = mv;
    gauge->cursor = (gauge->cursor + 1) % 5;
    if (gauge->count < 5)
        ++gauge->count;

    uint32_t sum = 0;
    const uint16_t *p = gauge->samples;
    do {
        sum += *p++;
    } while (p != gauge->samples + gauge->count);
    uint16_t average = sum / gauge->count;

    gauge->step = pick_step(gauge, average, charging);
    return bars(gauge->step);
}

void battery_debounce_init(Debounce *button)
{
    if (button) {
        button->low = button->high = 0;
        button->value = UINT8_MAX;
    }
}
