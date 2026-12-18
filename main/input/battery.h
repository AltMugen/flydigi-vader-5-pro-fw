#ifndef MAIN_BATTERY_H
#define MAIN_BATTERY_H

#include <stdint.h>
#include "debounce.h"

typedef struct {
    uint16_t samples[5];
    uint8_t cursor, count, step;
} BatteryGauge;

extern const uint16_t charging_mv[11], discharging_mv[11];
void battery_gauge_init(BatteryGauge *gauge);
void battery_set_voltage(uint16_t mv, uint8_t enabled);
uint16_t battery_voltage(uint16_t measured);
uint16_t battery_read_mv(void);
uint8_t battery_bars(BatteryGauge *gauge, uint16_t mv, uint8_t charging);
void battery_debounce_init(Debounce *button);

#endif
