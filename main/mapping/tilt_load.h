#ifndef MAIN_MAPPING_TILT_LOAD_H
#define MAIN_MAPPING_TILT_LOAD_H

#include <stdbool.h>
#include <stdint.h>

/* Whether load_gyro_mappings() would take the records. Changes nothing. */
bool check_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                         uint8_t layers);
bool load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                        uint8_t layers);

#endif
