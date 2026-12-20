#ifndef MAIN_MAPPING_GEOMETRY_H
#define MAIN_MAPPING_GEOMETRY_H

#include <stdbool.h>
#include <stdint.h>

uint16_t zone_threshold(uint16_t value, uint16_t previous, uint16_t margin, uint16_t maximum);
uint8_t axis_ratio(int32_t x, int32_t y);
bool in_sector(int16_t x, int16_t y, uint8_t mode, uint8_t sector);

#endif
