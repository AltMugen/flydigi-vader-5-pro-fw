#include "system/record_reads.h"
#include "haptics/channels.h"
#include "haptics/required.h"
#include "input/calibration.h"
#include "lighting/presets.h"
#include "profile/cache.h"
#include "profile/defaults.h"
#include "profile/live_lighting.h"
#include "storage/keys.h"
#include "storage/records.h"
#include "system/device.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/live_records.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"
#include "system/settings.h"
#include "system/status.h"
#include <stddef.h>
#include <string.h>

/* Copies a record out whole. Returns its size, or 0 when it is empty or
 * does not fit. */
static uint16_t copy_out(uint8_t *out, uint16_t capacity, const void *record, uint16_t size)
{
    if (!size || size > capacity)
        return 0;
    memcpy(out, record, size);
    return size;
}

/* The link record as a host reads it. */
static uint16_t read_link(uint8_t *out, uint16_t capacity)
{
    const DeviceStatus *s = device_status();
    const uint8_t record[] = {s->mode,         s->transport, s->link,  s->active,
                              s->resume,       s->charging,  s->cable, s->percent,
                              s->battery_step, s->flags,     s->extra};
    return copy_out(out, capacity, record, sizeof record);
}

/* GPA6 RAM IDs select complete snapshots. Flash keys identify individual
 * records and include a slot number for mapping, lighting and motors. */
uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    if (!capacity)
        return 0;

    switch (kind) {
        case CURRENT_LINK:
            return read_link(out, capacity);
        case CURRENT_SETTINGS:
            return copy_out(out, capacity, settings(), sizeof(Settings));
        case CURRENT_DEVICE:
            return copy_out(out, capacity, device_info(), sizeof(DeviceInfo));
        case CURRENT_STICKS:
            return copy_out(out, capacity, stick_record(), sizeof(StickRecord));
        case CURRENT_LIGHTING:
            return copy_out(out, capacity, lighting_data(), lighting_size());
        case CURRENT_MAPPING:
            return copy_out(out, capacity, cache_data(), cache_size());
        case CURRENT_HAPTICS:
            /* The stored profile, then the one a program has overridden it with. */
            if (capacity < 2 * sizeof(HapticProfile))
                break;
            memcpy(out, haptic_profile(), sizeof(HapticProfile));
            memcpy(out + sizeof(HapticProfile), haptic_overrides(), sizeof(HapticProfile));
            return 2 * sizeof(HapticProfile);
        case CURRENT_GYRO:
            return copy_out(out, capacity, published_gyro(), sizeof(GyroRecord));
        case CURRENT_HAPTIC_CONFIG:
            return hcfg_export(out, capacity);
        case CURRENT_STICK_CONFIG:
            return dbcf_export(out, capacity);
        case CURRENT_REBOUND_CONFIG:
            return rbcf_export(out, capacity);
#ifdef F5_DYNAMIC_LIGHTING
        case CURRENT_ANIMATION:
        case CURRENT_LIGHT_STATUS:
            return kind == CURRENT_ANIMATION ? dynamic_animation_export(out, capacity)
                                             : dynamic_status_export(out, capacity);

        case CURRENT_DYNAMIC_LIGHTING: {
            size_t size = 0;
            if (!dynamic_lighting_export(out, capacity, &size) || size > UINT16_MAX)
                return 0;
            return (uint16_t)size;
        }
        case CURRENT_DYNAMIC_REACTIONS: {
            size_t size = 0;
            if (!dynamic_lighting_export_reactions(out, capacity, &size) || size > UINT16_MAX)
                return 0;
            return (uint16_t)size;
        }
#endif
    }
    return 0;
}

/* The factory value of a record that flash does not hold. */
static uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint16_t size = 0;
    const void *record;
    if (!capacity)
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
    return copy_out(out, capacity, record, size);
}

uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity)
{
    if (!capacity)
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
        case KEY_AUDIO ... KEY_MODE - 1:
            size = read_blob(key, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        case KEY_SLOT:
            *out = settings()->slot;
            return 1;
        case KEY_GLOBAL:
            size = read_named(GLOBAL_KEY, out, capacity);
            if (size >= sizeof(GlobalConfig))
                return sizeof(GlobalConfig);
            return read_default(key, out, capacity);
        case KEY_MODE:
            size = read_named(MODE_KEY, out, capacity);
            if (size)
                return size;
            *out = settings()->mode;
            return 1;
        default:
            return 0;
    }
}

/* Only the selected slot has a live copy. Stored reads accept any slot. */
uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint8_t slot = settings()->slot;
    if (!capacity)
        return 0;

    switch (key) {
        case KEY_STICKS:
            return copy_out(out, capacity, stick_record(), sizeof(StickRecord));
        case KEY_IMU:
            return copy_out(out, capacity, published_gyro(), sizeof(GyroRecord));
        case KEY_LIGHTING ... KEY_SLOT - 1:
            if (key != (uint8_t)(KEY_LIGHTING + slot))
                break;
            return copy_out(out, capacity, lighting_data(), lighting_size());
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (key != (uint8_t)(KEY_MAPPING + slot))
                break;
            return copy_out(out, capacity, cache_data(), cache_size());
        case KEY_AUDIO ... KEY_MODE - 1:
            if (key != (uint8_t)(KEY_AUDIO + slot))
                break;
            return copy_out(out, capacity, haptic_profile(), sizeof(HapticProfile));
        case KEY_SLOT:
            *out = slot;
            return 1;
        case KEY_MODE:
            *out = settings()->mode;
            return 1;
        case KEY_GLOBAL:
            return copy_out(out, capacity, &settings()->global, sizeof(GlobalConfig));
        default:
            break;
    }
    return 0;
}
