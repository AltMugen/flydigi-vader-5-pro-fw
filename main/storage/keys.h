#ifndef MAIN_KEYS_H
#define MAIN_KEYS_H

#include <stdint.h>

enum {
    RECORD_CALIBRATION = 1,
    RECORD_MAPPING,
    RECORD_LIGHTING,
    RECORD_CONFIG,
    RECORD_AUDIO
};

typedef struct {
    const char *name;
    uint16_t size; /* Zero for variable-length records. */
    uint8_t kind;
} StorageKey;

extern const char stick_key[], imu_key[], factory_stick_key[];
extern const char mode_key[], global_key[];
extern const char device_id_key[];

const StorageKey *storage_key(uint8_t index);

#endif
