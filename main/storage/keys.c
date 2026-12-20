#include "storage/keys.h"
#include "storage/port.h"
#include <stddef.h>

/* The release passes a non-null pointer with zero entries to ef_env_init. */
const ef_env default_settings[1] = {0};
const size_t default_setting_count = 0;

/* A record without a size has a variable length. */
static const StorageKey keys[] = {
    {.name = NULL},
    {.name = STICK_KEY, .kind = RECORD_CALIBRATION},
    {.name = IMU_KEY, .kind = RECORD_CALIBRATION},
    {.name = "dev_map_0", .kind = RECORD_MAPPING},
    {.name = "dev_map_1", .kind = RECORD_MAPPING},
    {.name = "dev_map_2", .kind = RECORD_MAPPING},
    {.name = "dev_map_3", .kind = RECORD_MAPPING},
    {.name = "dev_map_4", .kind = RECORD_MAPPING},
    {.name = "dev_map_5", .kind = RECORD_MAPPING},
    {.name = "dev_map_6", .kind = RECORD_MAPPING},
    {.name = "dev_map_7", .kind = RECORD_MAPPING},
    {.name = "dev_map_8", .kind = RECORD_MAPPING},
    {.name = "dev_lit_0", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_1", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_2", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_3", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_4", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_5", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_6", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_7", .kind = RECORD_LIGHTING},
    {.name = "dev_lit_8", .kind = RECORD_LIGHTING},
    {.name = "fdg_cfg_index", .size = 1, .kind = RECORD_CONFIG},
    {.name = "dev_aud_0", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_1", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_2", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_3", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_4", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_5", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_6", .size = 32, .kind = RECORD_AUDIO},
    {.name = "dev_aud_7", .size = 32, .kind = RECORD_AUDIO},
    {.name = mode_key, .size = 1, .kind = RECORD_CONFIG},
    {.name = global_key, .size = 80, .kind = RECORD_CONFIG},
    {.name = FACTORY_STICK_KEY, .kind = RECORD_CALIBRATION},
};

const StorageKey *storage_key(uint8_t index)
{
    return index < sizeof(keys) / sizeof(*keys) ? &keys[index] : NULL;
}
