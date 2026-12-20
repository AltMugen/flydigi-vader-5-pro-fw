#include "changes.h"
#include "device.h"
#include "settings.h"
#include "status.h"
#include "lighting/record.h"
#include "base/trace.h"
#include "haptics/profile.h"
#include "input/calibration.h"
#include "protocol/diagnostics.h"
#include "protocol/transfer.h"
#include "profile/cache.h"
#include "profile/current.h"
#include "storage/records.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* What the host can read back: whole live structures, single records as
 * they are in use, and single records as flash holds them. */

/* The link record as a host reads it. */
static uint16_t read_link(uint8_t *out, uint16_t capacity)
{
    const DeviceStatus *s = device_status();
    const uint8_t record[] = {s->mode,         s->transport, s->link,  s->active,
                              s->resume,       s->charging,  s->cable, s->percent,
                              s->battery_step, s->flags,     s->extra};
    if (capacity < sizeof record)
        return 0;
    memcpy(out, record, sizeof record);
    return sizeof record;
}

/* GPA6 RAM IDs select complete snapshots. Flash keys identify individual
 * records and include a slot number for mapping, lighting and motors. */
static uint16_t read_current(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (kind) {
        case CURRENT_LINK:
            return read_link(out, capacity);
        case CURRENT_SETTINGS:
            if (capacity < sizeof(Settings))
                break;
            memcpy(out, settings(), sizeof(Settings));
            return sizeof(Settings);
        case CURRENT_DEVICE:
            if (capacity < sizeof(DeviceInfo))
                break;
            memcpy(out, device_info(), sizeof(DeviceInfo));
            return sizeof(DeviceInfo);
        case CURRENT_STICKS:
            if (capacity < sizeof(StickRecord))
                break;
            memcpy(out, stick_record(), sizeof(StickRecord));
            return sizeof(StickRecord);
        case CURRENT_LIGHTING:
            size = lighting_size();
            if (!size || capacity < size)
                break;
            memcpy(out, lighting_data(), size);
            return size;
        case CURRENT_MAPPING:
            size = cache_size();
            if (!size || capacity < size)
                break;
            memcpy(out, cache_data(), size);
            return size;
        case CURRENT_HAPTICS:
            if (capacity < 2 * sizeof(HapticProfile))
                break;
            memcpy(out, haptic_profile(), sizeof(HapticProfile));
            memcpy(out + sizeof(HapticProfile), haptic_overrides(), sizeof(HapticProfile));
            return 2 * sizeof(HapticProfile);
        case CURRENT_GYRO:
            if (capacity < sizeof(GyroRecord))
                break;
            memcpy(out, published_gyro(), sizeof(GyroRecord));
            return sizeof(GyroRecord);
    }
    return 0;
}

static uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint16_t size = 0;
    const void *record;
    if (!out || !capacity)
        return 0;
    switch (key) {
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            record = default_mapping(&size);
            break;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            record = default_lighting(device_info()->model, &size);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            record = default_audio(&size);
            break;
        case KEY_GLOBAL:
            record = default_global(&size);
            break;
        default:
            return 0;
    }
    if (!record || !size || size > capacity)
        return 0;
    memcpy(out, record, size);
    return size;
}

static uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out, uint8_t capacity,
                             uint8_t *written, uint8_t source)
{
    uint8_t id = 0;
    uint16_t chunks = 0;
    if (capacity < 5 || !size || transfer_start(size, &id, &chunks))
        return 0xff;
    out[0] = id;
    out[1] = chunks;
    out[2] = chunks >> 8;
    out[3] = size;
    out[4] = size >> 8;
    *written = 5;
    trace_log("mbx U BlbDS %c r%u id%u", source, key, id);
    return 0;
}

uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    return read_current(kind, out, capacity);
}

static uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity)
{
    if (!out || !capacity)
        return 0;

    size_t size;
    switch (key) {
        case KEY_STICKS:
            return read_named(STICK_KEY, out, capacity);
        case KEY_IMU:
            return read_named(IMU_KEY, out, capacity);
        case KEY_FACTORY_STICKS:
            return read_named(FACTORY_STICK_KEY, out, capacity);
        case KEY_MAPPING ... KEY_LIGHTING - 1:
        case KEY_LIGHTING ... KEY_SLOT - 1:
            size = read_blob(key, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        case KEY_SLOT:
            *out = settings()->slot;
            return 1;
        case KEY_AUDIO ... KEY_MODE - 1: {
            const StorageKey *entry = storage_key(key);
            if (!entry)
                return 0;
            size = read_named(entry->name, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        }
        case KEY_GLOBAL: {
            size = read_named(global_key, out, capacity);
            if (size >= sizeof(GlobalConfig))
                return sizeof(GlobalConfig);
            uint16_t len = 0;
            const void *preset = default_global(&len);
            if (!preset || !len || len > capacity)
                return 0;
            memcpy(out, preset, len);
            return len;
        }
        case KEY_MODE:
            size = read_named(mode_key, out, capacity);
            if (size)
                return size;
            *out = settings()->mode;
            return 1;
        default:
            return 0;
    }
}

/* Only the selected slot has a live copy. Stored reads accept any slot. */
static uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint8_t slot = settings()->slot;
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (key) {
        case KEY_STICKS:
            if (capacity < sizeof(StickRecord))
                break;
            memcpy(out, stick_record(), sizeof(StickRecord));
            return sizeof(StickRecord);
        case KEY_IMU:
            if (capacity < sizeof(GyroRecord))
                break;
            memcpy(out, published_gyro(), sizeof(GyroRecord));
            return sizeof(GyroRecord);
        case KEY_LIGHTING ... KEY_SLOT - 1:
            if (key != (uint8_t)(KEY_LIGHTING + slot))
                break;
            size = lighting_size();
            if (!size || size > capacity)
                break;
            memcpy(out, lighting_data(), size);
            return size;
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (key != (uint8_t)(KEY_MAPPING + slot))
                break;
            size = cache_size();
            if (!size || size > capacity)
                break;
            memcpy(out, cache_data(), size);
            return size;
        case KEY_AUDIO ... KEY_MODE - 1:
            if (key != (uint8_t)(KEY_AUDIO + slot) || capacity < sizeof(HapticProfile))
                break;
            memcpy(out, haptic_profile(), sizeof(HapticProfile));
            return sizeof(HapticProfile);
        case KEY_SLOT:
            *out = slot;
            return 1;
        case KEY_MODE:
            *out = settings()->mode;
            return 1;
        case KEY_GLOBAL:
            if (capacity < sizeof(GlobalConfig))
                break;
            memcpy(out, &settings()->global, sizeof(GlobalConfig));
            return sizeof(GlobalConfig);
        default:
            break;
    }
    return 0;
}

static bool has_record_key(const uint8_t *request)
{
    if (request[3] < 3)
        return false;
    return true;
}

/* F, R and B identify flash records, live records and whole snapshots
 * respectively in the transfer log. The reply describes the queued blob. */
uint8_t read_settings(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                      uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 0x41: {
            uint16_t limit = 0;
            if (request[3] < 3)
                return 0xfd;
            uint8_t *data = transfer_buffer(&limit);
            if (!data)
                return 0xff;
            uint8_t key = request[6];
            uint16_t bytes = read_stored(key, data, limit);
            return dispatch_blob(bytes, key, out, capacity, written, 'F');
        }
        case 0x42:
            if (!has_record_key(request))
                return 0xfd;
            return transfer_commit(request[6]) ? 0xff : 0;
        case 0x43:
            if (!has_record_key(request))
                return 0xfd;
            return transfer_abort(request[6]) ? 0xff : 0;
        case 0x44:
            if (request[3] < 5)
                return 0xfd;
            return transfer_retry(request[6], request[7] | request[8] << 8) ? 0xff : 0;
        case 0x46: {
            uint16_t limit = 0;
            if (has_record_key(request)) {
                uint8_t *data = transfer_buffer(&limit);
                if (!data)
                    return 0xff;
                uint8_t key = request[6];
                uint16_t bytes = read_live(key, data, limit);
                return dispatch_blob(bytes, key, out, capacity, written, 'R');
            }
            return 0xfd;
        }
        case 0x47: {
            uint16_t limit = 0;
            if (!has_record_key(request))
                return 0xfd;
            uint8_t *data = transfer_buffer(&limit);
            if (!data)
                return 0xff;
            uint8_t key = request[6];
            uint16_t bytes = read_current(key, data, limit);
            return dispatch_blob(bytes, key, out, capacity, written, 'B');
        }
        default:
            return 0xfe;
    }
}
