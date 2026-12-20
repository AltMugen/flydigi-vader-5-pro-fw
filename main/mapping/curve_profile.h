#ifndef MAIN_MAPPING_CURVE_PROFILE_H
#define MAIN_MAPPING_CURVE_PROFILE_H

#include "mapping/curves.h"
#include <stdbool.h>
#include <stdint.h>

void index_curves(const CurveProfile *profile, CurveIndex *result);
bool load_curves(const uint8_t *data, uint32_t offset, uint32_t size);

#endif
