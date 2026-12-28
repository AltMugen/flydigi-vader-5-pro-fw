#ifndef MAIN_STICK_PIPELINE_H
#define MAIN_STICK_PIPELINE_H

#include "input/stick.h"

/* Global controls for the two stick stages; default is both enabled. */
enum { STICK_JITTER = 1, STICK_REBOUND = 2, STICK_FILTERS = STICK_JITTER | STICK_REBOUND };
uint8_t stick_filters(void);
void stick_filters_set(uint8_t enabled);
#include <stdint.h>

/* One pass over the four axes: raw holds ADC counts, axes receives the result
 * and ms is the time since the pass before. */
void process_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, uint16_t ms);

#endif
