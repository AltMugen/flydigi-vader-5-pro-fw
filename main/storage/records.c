#include "records.h"
#include "profile.h"
#include "system/device.h"
#include <easyflash.h>
#include <stdbool.h>
#include <string.h>

static int copy_default(void *out, uint16_t capacity, const void *(*get)(uint16_t *size))
{
    uint16_t size = 0;
    const void *data = get(&size);
    /* A fallback is either copied in full and padded or discarded. */
    if (data && size) {
        if (size > capacity) {
            memset(out, 0, capacity);
            return 0;
        }
        memcpy(out, data, size);
        if (size < capacity)
            memset((uint8_t *)out + size, 0, capacity - size);
        return 0;
    }
    memset(out, 0, capacity);
    return 0;
}

static int reset_lighting(void *out, uint16_t size)
{
    uint16_t length = 0;
    const void *data = default_lighting(device_info()->model, &length);
    if (data && length && length <= size) {
        memcpy(out, data, length);
        if (length < size)
            memset((uint8_t *)out + length, 0, size - length);
    } else {
        memset(out, 0, size);
    }
    return 0;
}

int reset_record(uint8_t index, void *out, uint16_t size)
{
    if (!out)
        return -1;
    switch (index) {
    case KEY_MAPPING ... KEY_LIGHTING - 1:
        return copy_default(out, size, default_mapping);
    case KEY_LIGHTING ... KEY_SLOT - 1:
        return reset_lighting(out, size);
    case KEY_AUDIO ... KEY_MODE - 1:
        return copy_default(out, size, default_audio);
    case KEY_MODE:
        return copy_default(out, size, default_mode);
    case KEY_GLOBAL:
        return copy_default(out, size, default_global);
    case KEY_SLOT:
        return copy_default(out, size, default_slot);
    default:
        memset(out, 0, size);
        return 0;
    }
}

static inline bool valid_slot_size(uint16_t size)
{
    if (size != sizeof(uint8_t))
        return false;
    return true;
}

int load_record(uint8_t index, void *out, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key || !out)
        return -1;
    if (index == KEY_SLOT) {
        if (!valid_slot_size(size))
            return -3;
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL) == 1)
            return 0;
        copy_default(out, size, default_slot);
        return 1;
    }
    /* A nonempty lighting record can be shorter than the current schema. */
    switch (index) {
    case KEY_STICKS:
    case KEY_IMU:
    case KEY_FACTORY_STICKS:
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL) != size)
            break;
        return 0;
    case KEY_LIGHTING ... KEY_SLOT - 1:
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL))
            return 0;
        reset_record(index, out, size);
        return 1;
    case KEY_AUDIO ... KEY_MODE - 1:
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL) != size)
            break;
        return 0;
    case KEY_MODE:
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL) == size)
            return 0;
        copy_default(out, size, default_mode);
        return 1;
    case KEY_GLOBAL:
        if ((uint16_t)ef_get_env_blob(key->name, out, size, NULL) >= size)
            return 0;
        copy_default(out, size, default_global);
        return 1;
    default:
        return -3;
    }
    reset_record(index, out, size);
    return 1;
}
