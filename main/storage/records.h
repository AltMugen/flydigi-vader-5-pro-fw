#ifndef MAIN_RECORDS_H
#define MAIN_RECORDS_H

#include "storage/keys.h"
#include <stdbool.h>

typedef enum {
    KEY_STICKS = 1,
    KEY_IMU,
    KEY_MAPPING = 3,
    KEY_LIGHTING = 12,
    KEY_SLOT = 21,
    KEY_AUDIO = 22,
    KEY_MODE = 30,
    KEY_GLOBAL,
    KEY_FACTORY_STICKS
} RecordId;

/* Finds the records in flash and formats the area when it holds none. Comes
 * before any other call here. */
void storage_init(void);

/* Records kept under a name of their own, outside the numbered table: the
 * calibration and the model. read_named() returns the stored size. */
uint16_t read_named(const char *name, void *out, uint16_t capacity);
bool write_named(const char *name, const void *data, uint16_t size);

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity);
/* False when the index names no record or flash refuses the change. */
bool write_blob(uint8_t index, const void *data, uint16_t size);
bool delete_blob(uint8_t index);

#endif
