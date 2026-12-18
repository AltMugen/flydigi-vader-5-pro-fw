#ifndef MAIN_RECORDS_H
#define MAIN_RECORDS_H

#include "keys.h"

enum {
    KEY_STICKS = 1, KEY_IMU,
    KEY_MAPPING = 3,
    KEY_LIGHTING = 12,
    KEY_SLOT = 21,
    KEY_AUDIO = 22,
    KEY_MODE = 30, KEY_GLOBAL, KEY_FACTORY_STICKS
};

uint16_t read_blob(uint8_t key, void *out, uint16_t capacity);
int write_blob(uint8_t key, const void *data, uint16_t size);
int delete_blob(uint8_t key);

#endif
