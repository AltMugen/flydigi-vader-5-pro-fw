#include "system/live_records.h"
#include "haptics/notify.h"
#include "haptics/profile.h"
#include "haptics/required.h"
#include "input/calibration.h"
#include "mapping/mapping.h"
#include "profile/cache.h"
#include "profile/live_lighting.h"
#include "profile/records.h"
#include "storage/keys.h"
#include "storage/records.h"
#include "system/device.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/settings.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"
#include "system/stage.h"
#include "system/write_queue.h"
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
        live.haptics.version != HAPTIC_PROFILE_VERSION)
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
    settings_mapping_changed();
    if (config->stick_bits != stick_bits)
        settings_resolution_changed();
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

void set_trigger_type(Side side, uint8_t type)
{
    if (side >= SIDES || type > 5)
        return;
    if (live.haptics.presets[side].type == type)
        return;
    HapticProfile profile = live.haptics;
    profile.presets[side].type = type;
    update_haptics(&profile, SAVE_NOW);
    request_haptics_reload(RELOAD_TRIGGERS);
}

/* Both answer false when the bytes are refused, and then nothing changed. The
 * cache writes the mapping by itself, so its delay goes there. */
static bool update_mapping(uint8_t *data, uint16_t size, SavePolicy save)
{
    if (cache_replace(data, size))
        return false;
    if (cache_active())
        enqueue_mapping();
    if (save != SAVE_NEVER)
        cache_schedule(cache_slot(), save == SAVE_LATER ? SAVE_DELAY : 0);
    settings_mapping_changed();
    return true;
}

static bool update_lighting(const uint8_t *data, uint16_t size, SavePolicy save)
{
    if (size > LIGHTING_CAPACITY)
        return false;
    uint8_t key = KEY_LIGHTING + settings()->slot;
#ifdef F5_DYNAMIC_LIGHTING
    /* A standard lighting write takes the lights back from the dynamic
     * adapter, so the stock software stays in control. */
    dynamic_lighting_enable(false);
#endif
    set_lighting(data, size, device_info()->model);
    settings_lighting_changed();
    save_live(key, lighting_data(), lighting_size(), save, SAVE_DELAY);
    return true;
}

bool set_snapshot(CurrentRecord kind, uint8_t *data, uint16_t size, SavePolicy save)
{
    if (!size)
        return false;
    switch (kind) {
        case CURRENT_MAPPING:
            return update_mapping(data, size, save);
        case CURRENT_LIGHTING:
            return update_lighting(data, size, save);
        case CURRENT_HAPTIC_CONFIG:
            return hcfg_commit(settings()->slot, data, size);
        case CURRENT_STICK_CONFIG:
            return dbcf_commit(data, size);
        case CURRENT_REBOUND_CONFIG:
            return rbcf_commit(data, size);
#ifdef F5_DYNAMIC_LIGHTING
        case CURRENT_ANIMATION:
            return dynamic_animation_configure(data, size);

        case CURRENT_DYNAMIC_LIGHTING:
            if (!dynamic_lighting_configure(data, size))
                return false;
            dynamic_lighting_enable(true);
            return true;

        case CURRENT_DYNAMIC_REACTIONS:
            if (!dynamic_lighting_configure_reactions(data, size))
                return false;
            dynamic_lighting_enable(true);
            return true;

#endif
        default:
            return false;
    }
}
