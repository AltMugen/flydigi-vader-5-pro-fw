#ifndef MAIN_MAPPING_VALIDATE_H
#define MAIN_MAPPING_VALIDATE_H

#include <stdbool.h>
#include <stdint.h>

bool validate_actions(const uint8_t *data, uint32_t size);
bool check_config(const uint8_t *data, uint32_t size);

#endif
