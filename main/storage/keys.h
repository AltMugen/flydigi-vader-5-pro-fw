#ifndef MAIN_KEYS_H
#define MAIN_KEYS_H

#include <stdint.h>

/* What a numbered record holds. */
typedef enum {
    RECORD_CALIBRATION = 1,
    RECORD_MAPPING,
    RECORD_LIGHTING,
    RECORD_CONFIG,
    RECORD_AUDIO
} RecordKind;

typedef struct {
    const char *name;
    uint16_t size; /* Zero for variable-length records. */
    uint8_t kind;  /* a RecordKind, kept in a byte for the size of the table */
} StorageKey;

#define STICK_KEY         "fdg_stick_cal"
#define FACTORY_STICK_KEY "fdg_stick_cal_factory"
#define IMU_KEY           "fdg_imu_cal"
#define DEVICE_ID_KEY     "f5.device_id_for_ip"
#define SLOT_KEY          "fdg_cfg_index"
#define MODE_KEY          "sys.mode"
#define GLOBAL_KEY        "sys.gcfg"

const StorageKey *storage_key(uint8_t index);

#endif
