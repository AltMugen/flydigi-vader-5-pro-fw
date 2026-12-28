#ifndef MAIN_STICK_PIPELINE_H
#define MAIN_STICK_PIPELINE_H

#include "input/stick.h"
#include <stdint.h>

/* Controls only the final jitter band, after center tracking and rebound. */
void stick_debounce_enable(bool enabled);
bool stick_debounce_enabled(void);
void stick_rebound_enable(bool enabled);
bool stick_rebound_enabled(void);

/* One pass over the four axes: raw holds ADC counts, axes receives the result
 * and ms is the time since the pass before. */
void process_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, uint16_t ms);

#endif
