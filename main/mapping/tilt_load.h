#ifndef MAIN_MAPPING_TILT_LOAD_H
#define MAIN_MAPPING_TILT_LOAD_H

#include <stdint.h>

int load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                       uint8_t layers);

#endif
