#ifndef MAIN_INPUT_PROCESS_H
#define MAIN_INPUT_PROCESS_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* Also starts the mode switch over, see mode_switch.h. */
void input_filters_init(void);
/* Takes effect at the next sample_battery(). */
void override_battery(uint16_t mv, bool enabled);

/* One pass over a fresh sample, in the order the caller runs them. Each
 * returns what it found and leaves acting on it to the caller. */
void smooth_axes(RawAxes *axes);
/* Measures the battery once a second, and otherwise repeats the stored
 * percentage. True when it measured; *changed when the level moved. */
bool sample_battery(BatteryReading *reading, uint32_t now, bool charging, uint8_t percent,
                    bool *changed);
/* The number of this sample. */
uint8_t count_sample(void);

#endif
