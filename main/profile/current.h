#ifndef MAIN_CURRENT_H
#define MAIN_CURRENT_H

#include "profile/save_policy.h"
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
/* Puts a mapping or a lighting record into use for the selected slot and saves
 * it. Not zero when the kind or the bytes are refused. */
uint8_t set_snapshot(CurrentRecord kind, const uint8_t *data, uint16_t size, SavePolicy save);
uint8_t mapping_active(void);
uint8_t mapping_slot(void);
const uint8_t *mapping_data(void);
uint16_t mapping_size(void);
uint8_t mapping_header(uint8_t slot, uint8_t *out);

#endif
