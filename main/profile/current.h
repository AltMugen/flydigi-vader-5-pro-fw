#ifndef MAIN_CURRENT_H
#define MAIN_CURRENT_H

#include <stdint.h>

typedef enum {
    CURRENT_LINK,
    CURRENT_SETTINGS,
    CURRENT_DEVICE,
    CURRENT_STICKS,
    CURRENT_LIGHTING,
    CURRENT_MAPPING,
    CURRENT_HAPTICS,
    CURRENT_GYRO
} CurrentRecord;

uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity);
uint8_t set_snapshot(CurrentRecord kind, const uint8_t *data, uint16_t size, uint16_t delay);
uint8_t mapping_active(void);
uint8_t mapping_slot(void);
uint8_t *mapping_data(void);
uint16_t mapping_size(void);
uint8_t mapping_header(uint8_t slot, uint8_t *out);

const uint8_t *lighting_data(void);
uint16_t lighting_size(void);
void set_lighting(const void *record, uint16_t length);
void load_lighting(uint8_t slot);

#endif
