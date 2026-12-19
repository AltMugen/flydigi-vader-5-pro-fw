#include "keys.h"
#include "port.h"
#include <stddef.h>

/* The release passes a non-null pointer with zero entries to ef_env_init. */
const ef_env default_settings[1] = {0};
const size_t default_setting_count = 0;

static const StorageKey keys[] = {
    {NULL, 0, 0},
    {STICK_KEY, 0, RECORD_CALIBRATION},
    {IMU_KEY, 0, RECORD_CALIBRATION},
    {"dev_map_0", 0, RECORD_MAPPING},
    {"dev_map_1", 0, RECORD_MAPPING},
    {"dev_map_2", 0, RECORD_MAPPING},
    {"dev_map_3", 0, RECORD_MAPPING},
    {"dev_map_4", 0, RECORD_MAPPING},
    {"dev_map_5", 0, RECORD_MAPPING},
    {"dev_map_6", 0, RECORD_MAPPING},
    {"dev_map_7", 0, RECORD_MAPPING},
    {"dev_map_8", 0, RECORD_MAPPING},
    {"dev_lit_0", 0, RECORD_LIGHTING},
    {"dev_lit_1", 0, RECORD_LIGHTING},
    {"dev_lit_2", 0, RECORD_LIGHTING},
    {"dev_lit_3", 0, RECORD_LIGHTING},
    {"dev_lit_4", 0, RECORD_LIGHTING},
    {"dev_lit_5", 0, RECORD_LIGHTING},
    {"dev_lit_6", 0, RECORD_LIGHTING},
    {"dev_lit_7", 0, RECORD_LIGHTING},
    {"dev_lit_8", 0, RECORD_LIGHTING},
    {"fdg_cfg_index", 1, RECORD_CONFIG},
    {"dev_aud_0", 32, RECORD_AUDIO},
    {"dev_aud_1", 32, RECORD_AUDIO},
    {"dev_aud_2", 32, RECORD_AUDIO},
    {"dev_aud_3", 32, RECORD_AUDIO},
    {"dev_aud_4", 32, RECORD_AUDIO},
    {"dev_aud_5", 32, RECORD_AUDIO},
    {"dev_aud_6", 32, RECORD_AUDIO},
    {"dev_aud_7", 32, RECORD_AUDIO},
    {mode_key, 1, RECORD_CONFIG},
    {global_key, 80, RECORD_CONFIG},
    {FACTORY_STICK_KEY, 0, RECORD_CALIBRATION},
};

const StorageKey *storage_key(uint8_t index)
{
    return index < sizeof(keys) / sizeof(*keys) ? &keys[index] : NULL;
}
