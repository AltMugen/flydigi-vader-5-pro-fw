#include "system/live_records.h"
#include "system/device.h"
#include "system/stage.h"
#include "system/settings.h"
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
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "storage/records.h"
#include <stdbool.h>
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

void update_sticks(const StickRecord *record)
{
    live.sticks = *record;
    RecordId key = startup_stage() == STAGE_FACTORY ? KEY_FACTORY_STICKS : KEY_STICKS;
    write_queue_schedule(key, &live.sticks, sizeof(live.sticks), 0);
}

void update_gyro(const GyroRecord *record)
{
    live.gyro = *record;
    write_queue_schedule(KEY_IMU, record, sizeof(*record), 0);
}

/* Queues the write of a live copy, which is read when the write happens.
 * `later` is how many passes SAVE_LATER waits. */
static void save_live(uint8_t key, const void *data, uint16_t size, SavePolicy save, uint16_t later)
{
    if (save != SAVE_NEVER)
        write_queue_schedule(key, data, size, save == SAVE_LATER ? later : 0);
}

void update_global(const GlobalConfig *config, SavePolicy save)
{
    uint8_t stick_bits = settings()->global.stick_bits;
    settings_set_global(config);
    notify_mapping();
    if (config->stick_bits != stick_bits)
        signal_connected();
    save_live(KEY_GLOBAL, &settings()->global, sizeof(settings()->global), save, SAVE_DELAY);
}

/* An edit from the host is written half a minute after the last one. */
enum { HAPTICS_SAVE_DELAY = 30000 };

/* Makes the profile the selected slot's. */
static void update_haptics(const HapticProfile *profile, SavePolicy save)
{
    uint8_t key = KEY_AUDIO + settings()->slot;
    live.haptics = *profile;
    save_live(key, &live.haptics, sizeof(live.haptics), save, HAPTICS_SAVE_DELAY);
}

void enqueue_mapping(void)
{
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

void save_haptic_profile(const HapticProfile *profile)
{
    update_haptics(profile, SAVE_LATER);
}

void set_trigger_type(uint8_t side, uint8_t type)
{
    if (side > 1 || type > 5)
        return;
    if (live.haptics.presets[side].type == type)
        return;
    HapticProfile profile = live.haptics;
    profile.presets[side].type = type;
    update_haptics(&profile, SAVE_NOW);
    refresh_haptics(1);
}

/* Both answer false when the bytes are refused, and then nothing changed. The
 * cache writes the mapping by itself, so its delay goes there. */
static bool update_mapping(const uint8_t *data, uint16_t size, SavePolicy save)
{
    if (cache_replace(data, size))
        return false;
    if (cache_active())
        enqueue_mapping();
    if (save != SAVE_NEVER)
        cache_schedule(cache_slot(), save == SAVE_LATER ? SAVE_DELAY : 0);
    notify_mapping();
    return true;
}

static bool update_lighting(const uint8_t *data, uint16_t size, SavePolicy save)
{
    if (size > LIGHTING_CAPACITY)
        return false;
    uint8_t key = KEY_LIGHTING + settings()->slot;
    set_lighting(data, size, device_info()->model);
    post_link_ready();
    save_live(key, lighting_data(), lighting_size(), save, SAVE_DELAY);
    return true;
}

uint8_t set_snapshot(CurrentRecord kind, const uint8_t *data, uint16_t size, SavePolicy save)
{
    if (!data || !size)
        return 1;
    switch (kind) {
        case CURRENT_MAPPING:
            return !update_mapping(data, size, save);
        case CURRENT_LIGHTING:
            return !update_lighting(data, size, save);
        default:
            return 1;
    }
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
