#ifndef MAIN_CURRENT_H
#define MAIN_CURRENT_H

#include <stdint.h>

enum {
    CURRENT_LINK, CURRENT_SETTINGS, CURRENT_DEVICE, CURRENT_STICKS,
    CURRENT_LIGHTING, CURRENT_MAPPING, CURRENT_HAPTICS, CURRENT_GYRO
};

uint16_t get_snapshot(uint8_t kind, uint8_t *out, uint16_t capacity);
uint8_t set_snapshot(uint8_t kind, const uint8_t *data, uint16_t size, uint16_t delay);
uint16_t read_current(uint8_t kind, uint8_t *out, uint16_t capacity);
uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity);
uint8_t mapping_active(void);
uint8_t mapping_slot(void);
uint8_t *mapping_data(void);
uint16_t mapping_size(void);
uint8_t mapping_header(uint8_t slot, uint8_t *out);

const uint8_t *lighting_data(void);
uint16_t lighting_size(void);
void set_lighting(const void *data, uint16_t size);
void load_lighting(uint8_t slot);

#endif
