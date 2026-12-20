#ifndef MAIN_MAPPING_VALIDATE_H
#define MAIN_MAPPING_VALIDATE_H

#include <stdint.h>

int validate_actions(const uint8_t *data, uint32_t size);
int check_config(const uint8_t *data, uint32_t size);

#endif
