#include "system/live_records.h"
#include "system/device.h"
#include "system/stage.h"
#include "system/settings.h"
#include "system/status.h"
#include "system/write_queue.h"
#include "display/indication.h"
#include "haptics/notify.h"
#include "haptics/profile.h"
#include "haptics/required.h"
#include "haptics/units.h"
#include "input/calibration.h"
#include "lighting/record.h"
#include "lighting/live.h"
#include "mapping/mapping.h"
#include "mapping/xmul.h"
#include "profile/cache.h"
#include "profile/current.h"
#include "profile/records.h"
#include "protocol/modes.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "storage/records.h"
#include <stddef.h>
#include <string.h>

/* The records in use that have no module of their own to hold them. The
 * mapping has the cache in profile/ and the lighting its live copy in
 * lighting/; the mode, the slot and the global settings are in settings.c. */
static struct {
    StickRecord sticks;
    /* The gyro calibration as flash holds it. */
    GyroRecord gyro;
    /* The gyro calibration a host reads: the stored one, or what
     * publish_gyro() put in its place. */
    GyroRecord published_gyro;
    /* The haptic profile of the selected slot. */
    HapticProfile haptics;
} live;

void load_calibration(void)
{
    if (read_named(STICK_KEY, &live.sticks, sizeof(live.sticks)) != sizeof(live.sticks) &&
        read_named(FACTORY_STICK_KEY, &live.sticks, sizeof(live.sticks)) != sizeof(live.sticks))
        memset(&live.sticks, 0, sizeof(live.sticks));

    if (read_named(IMU_KEY, &live.gyro, sizeof(live.gyro)) != sizeof(live.gyro))
        memset(&live.gyro, 0, sizeof(live.gyro));
    live.published_gyro = live.gyro;
}

void load_lighting(uint8_t slot)
{
    uint16_t length = read_blob(KEY_LIGHTING + slot, lighting_buffer(), LIGHTING_CAPACITY);
    lighting_loaded(length, device_info()->model);
}

/* The haptic profile of a slot, or the default when flash holds none that
 * this firmware accepts. */
void load_haptics(uint8_t slot)
{
    RecordId key = KEY_AUDIO + slot;
    if (load_record(key, &live.haptics, sizeof(live.haptics)) ||
        live.haptics.version != PROFILE_VERSION)
        reset_record(key, &live.haptics, sizeof(live.haptics));
}

const HapticProfile *haptic_profile(void)
{
    return &live.haptics;
}

const StickRecord *stick_record(void)
{
    return &live.sticks;
}

const GyroRecord *gyro_record(void)
{
    return &live.gyro;
}

const GyroRecord *published_gyro(void)
{
    return &live.published_gyro;
}

void publish_gyro(const GyroRecord *record)
{
    if (record)
        memcpy(&live.published_gyro, record, sizeof(live.published_gyro));
}

/* Queues the write of a record. A record that has a live copy is written from
 * that copy as it is when the delay runs out, whatever the caller passed; only
 * the gyro calibration is written from the caller's bytes. */
void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    switch (key) {
        case KEY_LIGHTING ... KEY_SLOT - 1:
            data = lighting_data();
            size = lighting_size();
            break;
        case KEY_STICKS:
        case KEY_FACTORY_STICKS:
            data = &live.sticks;
            size = sizeof(live.sticks);
            break;
        case KEY_MODE:
            data = &settings()->mode;
            size = sizeof(settings()->mode);
            break;
        case KEY_GLOBAL:
            data = &settings()->global;
            size = sizeof(settings()->global);
            break;
        case KEY_SLOT:
            data = &settings()->slot;
            size = sizeof(settings()->slot);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            data = &live.haptics;
            size = sizeof(live.haptics);
            break;
        default:
            break;
    }
    write_queue_schedule(key, data, size, delay);
}

enum { NO_SAVE = UINT16_MAX };

void enqueue_mapping(void)
{
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

static int enqueue_active_mapping(void)
{
    if (!cache_active())
        return -1;
    enqueue_mapping();
    return 0;
}

void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    const uint8_t *bytes = data;
    switch (key) {
        case KEY_STICKS:
            if (data && size <= sizeof(live.sticks))
                memcpy(&live.sticks, data, size);
            if (delay != NO_SAVE) {
                RecordId id = startup_stage() == STAGE_FACTORY ? KEY_FACTORY_STICKS : KEY_STICKS;
                schedule_write(id, &live.sticks, sizeof(live.sticks), delay);
            }
            break;
        case KEY_IMU:
            if (data && size <= sizeof(live.gyro))
                memcpy(&live.gyro, data, size);
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (data && size)
                cache_replace(data, size);
            enqueue_active_mapping();
            cache_schedule(cache_slot(), delay);
            break;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            set_lighting(data, size, device_info()->model);
            post_link_ready();
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_SLOT:
            if (data && size >= sizeof(settings()->slot)) {
                settings_set_slot(*bytes);
                notify_mapping();
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            if (data && size <= sizeof(live.haptics))
                memcpy(&live.haptics, data, size);
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            else
                write_queue_cancel(key);
            break;
        case KEY_MODE:
            if (data && size >= sizeof(settings()->mode)) {
                uint8_t mode = normalize_mode(*bytes);
                settings_set_mode(mode);
                status_mode(mode);
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_GLOBAL: {
            unsigned bits = settings()->global.stick_bits;
            if (data && size <= sizeof(GlobalConfig)) {
                /* Only a full profile can signal a resolution change. */
                unsigned next = bits;
                if (size == sizeof(GlobalConfig))
                    next = ((const GlobalConfig *)data)->stick_bits;
                settings_set_global(data, size);
                notify_mapping();
                if (next != bits)
                    signal_connected();
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        }
        default:
            break;
    }
}

/* An edit from the host is written half a minute after the last one. */
void save_haptic_profile(const HapticProfile *profile)
{
    update_record(KEY_AUDIO + settings()->slot, profile, sizeof(*profile), 30000);
}

void set_trigger_type(uint8_t side, uint8_t type)
{
    if (side > 1 || type > 5)
        return;
    if (live.haptics.presets[side].type == type)
        return;
    live.haptics.presets[side].type = type;
    update_record(KEY_AUDIO + settings()->slot, &live.haptics, sizeof(live.haptics), 0);
    refresh_haptics(1);
}

uint8_t set_snapshot(CurrentRecord kind, const uint8_t *data, uint16_t size, uint16_t delay)
{
    if (!data || !size)
        return 1;
    if (kind == CURRENT_MAPPING) {
        if (cache_replace(data, size))
            return 1;
        enqueue_active_mapping();
        cache_schedule(cache_slot(), delay);
        notify_mapping();
        return 0;
    }
    if (kind == CURRENT_LIGHTING) {
        uint8_t slot = settings()->slot;
        if (size > 256)
            return 1;
        set_lighting(data, size, device_info()->model);
        post_link_ready();
        if (delay != NO_SAVE)
            schedule_write(KEY_LIGHTING + slot, data, size, delay);
        return 0;
    }
    return 1;
}

uint8_t mapping_active(void)
{
    return cache_active() != 0;
}

uint8_t mapping_slot(void)
{
    return cache_slot();
}

const uint8_t *mapping_data(void)
{
    return cache_data();
}

uint16_t mapping_size(void)
{
    return cache_size();
}

uint8_t mapping_header(uint8_t slot, uint8_t *out)
{
    if (cache_active() && cache_slot() == slot && cache_size() >= MAPPING_HEADER) {
        const uint8_t *data = cache_data();
        out[0] = data[0];
        out[1] = data[1];
        out[2] = data[2];
        out[3] = data[3];
        return MAPPING_HEADER;
    }
    return read_blob(KEY_MAPPING + slot, out, MAPPING_HEADER) >= MAPPING_HEADER ? MAPPING_HEADER
                                                                                : 0;
}
