#ifndef MAIN_INPUT_AXIS_SMOOTHING_H
#define MAIN_INPUT_AXIS_SMOOTHING_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int32_t value[6];
    bool initialized;
} AxisFilter;

void axis_filter_init(AxisFilter *filter);
void filter_axes(const int32_t raw[6], AxisFilter *filter, uint32_t result[6]);

#endif
