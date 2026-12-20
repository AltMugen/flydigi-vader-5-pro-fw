#ifndef MAIN_INPUTS_H
#define MAIN_INPUTS_H

#include "base/frame.h"
#include "base/sampling.h"
#include <stdbool.h>

void controls_init(void);
void controls_sample(Inputs *inputs);
void clear_overrides(void);
void override_controls(uint8_t flags, const uint8_t *values, uint8_t size);
void input_filters_init(void);
void override_battery(uint16_t mv, uint8_t enabled);

/* One pass over a fresh sample, in the order the caller runs them. Each
 * returns what it found and leaves acting on it to the caller. */
void smooth_inputs(Inputs *inputs);
/* True when the mode switch has settled in a new position. */
bool debounce_switch(uint8_t position);
/* Measures the battery once a second, and otherwise repeats the stored
 * percentage. True when it measured; *changed when the level moved. */
bool sample_battery(Inputs *inputs, uint32_t now, uint8_t charging, uint8_t percent, bool *changed);
void count_inputs(Inputs *inputs);
uint8_t stable_mode(void);
uint8_t mode_changes(void);
int imu_init(void);
void imu_sample(Inputs *inputs);

#endif
