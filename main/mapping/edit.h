#ifndef MAIN_MAPPING_EDIT_H
#define MAIN_MAPPING_EDIT_H

#include <stdint.h>

enum { EDIT_BUTTON, EDIT_TURBO, EDIT_STICK };
int edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t kind,
                 uint8_t target, uint8_t flags);
int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id, uint8_t right_id,
                uint8_t field, uint8_t left, uint8_t right);

#endif
