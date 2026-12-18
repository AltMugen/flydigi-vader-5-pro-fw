#ifndef MAIN_INPUT_FILTER_H
#define MAIN_INPUT_FILTER_H

#include <stdint.h>

typedef struct {
    int32_t value[6];
    uint8_t initialized;
} AxisFilter;

void axis_filter_init(AxisFilter *filter);
void filter_axes(const int32_t raw[6], AxisFilter *filter, uint32_t result[6]);

#endif
