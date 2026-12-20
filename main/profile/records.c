#include "records.h"
#include "defaults.h"
#include "lighting/record.h"
#include "storage/records.h"
#include "system/device.h"
#include <stdbool.h>
#include <string.h>

/* The records by what they hold: each kind has its own rule for a missing or
 * short record and its own default. */

static int copy_default(void *out, uint16_t capacity, const void *(*get)(uint16_t *size))
{
    uint16_t size = 0;
    const void *data = get(&size);
    /* A fallback is either copied in full and padded or discarded. */
    if (data && size) {
        if (size > capacity) {
            memset(out, 0, capacity);
            return RECORD_OK;
        }
        memcpy(out, data, size);
        if (size < capacity)
            memset((uint8_t *)out + size, 0, capacity - size);
        return RECORD_OK;
    }
    memset(out, 0, capacity);
    return RECORD_OK;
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
    return RECORD_OK;
}

int reset_record(uint8_t index, void *out, uint16_t size)
{
    if (!out)
        return RECORD_UNKNOWN;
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
            return RECORD_OK;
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
        return RECORD_UNKNOWN;
    if (index == KEY_SLOT) {
        if (!valid_slot_size(size))
            return RECORD_NOT_LOADED;
        if (read_named(key->name, out, size) == 1)
            return RECORD_OK;
        copy_default(out, size, default_slot);
        return RECORD_DEFAULT;
    }
    /* A nonempty lighting record can be shorter than the current schema. */
    switch (index) {
        case KEY_STICKS:
        case KEY_IMU:
        case KEY_FACTORY_STICKS:
            if (read_named(key->name, out, size) != size)
                break;
            return RECORD_OK;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            if (read_named(key->name, out, size))
                return RECORD_OK;
            reset_record(index, out, size);
            return RECORD_DEFAULT;
        case KEY_AUDIO ... KEY_MODE - 1:
            if (read_named(key->name, out, size) != size)
                break;
            return RECORD_OK;
        case KEY_MODE:
            if (read_named(key->name, out, size) == size)
                return RECORD_OK;
            copy_default(out, size, default_mode);
            return RECORD_DEFAULT;
        case KEY_GLOBAL:
            if (read_named(key->name, out, size) >= size)
                return RECORD_OK;
            copy_default(out, size, default_global);
            return RECORD_DEFAULT;
        default:
            return RECORD_NOT_LOADED;
    }
    reset_record(index, out, size);
    return RECORD_DEFAULT;
}

static inline int store_record(const StorageKey *key, const void *data, uint16_t size, int error)
{
    return write_named(key->name, data, size) ? RECORD_OK : error;
}

static inline int save_calibration(const StorageKey *key, const void *data, uint16_t size)
{
    if (!data || !size)
        return RECORD_EMPTY_CALIBRATION;
    return store_record(key, data, size, RECORD_WRITE_FAILED);
}

static inline int save_lighting(const StorageKey *key, const void *data, uint16_t size)
{
    if (!data || !size)
        return RECORD_EMPTY_LIGHTING;
    return store_record(key, data, size, RECORD_LIGHTING_FAILED);
}

int save_record(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return RECORD_UNKNOWN;
    if (index == KEY_SLOT) {
        if (!data || size != 1)
            return RECORD_INVALID;
        return store_record(key, data, size, RECORD_WRITE_FAILED);
    }

    switch (index) {
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            /* Mappings use their own storage path. */
            return RECORD_NOT_SAVED;
        case KEY_STICKS:
        case KEY_IMU:
        case KEY_FACTORY_STICKS:
            return save_calibration(key, data, size);
        case KEY_LIGHTING ... KEY_SLOT - 1:
            return save_lighting(key, data, size);
        case KEY_AUDIO ... KEY_MODE - 1:
            if (!data)
                return RECORD_INVALID;
            return store_record(key, data, size, RECORD_WRITE_FAILED);
        default:
            if ((index != KEY_MODE && index != KEY_GLOBAL) || !data)
                return RECORD_INVALID;
            return store_record(key, data, size, RECORD_WRITE_FAILED);
    }
}
