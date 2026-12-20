#ifndef MAIN_STICK_PIPELINE_H
#define MAIN_STICK_PIPELINE_H

#include "input/stick.h"
#include <stdint.h>

/* One pass over the four axes: raw holds ADC counts, axes receives the result
 * and ms is the time since the pass before. */
void process_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, uint16_t ms);

#endif
