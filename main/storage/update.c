#include "system/scheduler.h"
#include "changes.h"
#include "cache.h"
#include "current.h"
#include "records.h"
#include "state.h"
#include "mapping/mapping.h"
#include "protocol/modes.h"
#include "protocol/transfer.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "lighting/indication.h"
#include <string.h>

enum { NO_SAVE = UINT16_MAX };

static void cancel_write(uint8_t key)
{
    for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = manager.pending + i;
        if (p->active && p->key == key)
            p->active = 0;
    }
}

static inline void queue_cached_mapping(void)
{
    if (!__builtin_expect(cache_active() != 0, 1))
        return;
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    const uint8_t *bytes = data;
    switch (key) {
    case KEY_STICKS:
        if (data && size <= sizeof(sticks))
            memcpy(&sticks, data, size);
        if (delay != NO_SAVE) {
            RecordId id = startup_stage() == STAGE_FACTORY ? KEY_FACTORY_STICKS : KEY_STICKS;
            schedule_write(id, &sticks, sizeof(sticks), delay);
        }
        break;
    case KEY_IMU:
        if (data && __builtin_expect_with_probability(size <= sizeof(gyro), 1, 0.4))
            memcpy(&gyro, data, size);
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        break;
    case KEY_MAPPING ... KEY_LIGHTING - 1:
        if (data && size) {
            cache_replace(data, size);
            release_blob(data);
        }
        queue_cached_mapping();
        cache_schedule(cache_slot(), delay);
        break;
    case KEY_LIGHTING ... KEY_SLOT - 1:
        set_lighting(data, size);
        post_link_ready();
        release_blob(data);
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        break;
    case KEY_SLOT:
        if (data && __builtin_expect_with_probability(size != 0, 1, 0.3)) {
            config.slot = *bytes;
            notify_mapping();
        }
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        break;
    case KEY_AUDIO ... KEY_MODE - 1:
        if (data && size <= sizeof(haptics))
            memcpy(&haptics, data, size);
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        else
            cancel_write(key);
        break;
    case KEY_MODE:
        if (data && __builtin_expect_with_probability(size != 0, 1, 0.3)) {
            config.mode = normalize_mode(*bytes);
            link.mode = config.mode;
        }
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        break;
    case KEY_GLOBAL: {
        unsigned bits = config.global.stick_bits;
        if (data && size <= sizeof(config.global)) {
            /* Only a full profile can signal a resolution change. */
            unsigned next = bits;
            if (size == sizeof(config.global))
                next = ((const GlobalConfig *)data)->stick_bits;
            memcpy(&config.global, data, size);
            notify_mapping();
            if (next != bits)
                signal_connected();
        }
        if (delay != NO_SAVE)
            schedule_write(key, data, size, delay);
        break;
    }
    case UPDATE_LINK:
        if (data && size <= sizeof(link))
            memcpy(&link, data, size);
        break;
    case UPDATE_DEVICE:
        if (data && size <= sizeof(device))
            memcpy(&device, data, size);
        break;
    }
}

static void delete_profile(uint8_t mapping, uint8_t lighting, uint8_t audio)
{
    delete_blob(mapping);
    delete_blob(lighting);
    delete_blob(audio);
}

static void reset_slot(uint8_t slot)
{
    uint8_t mapping = KEY_MAPPING + slot;
    uint8_t lighting = KEY_LIGHTING + slot;
    uint8_t audio = KEY_AUDIO + slot;
    cache_cancel(slot);
    cancel_write(lighting);
    cancel_write(audio);
    delete_profile(mapping, lighting, audio);
}

void reset_config(uint8_t mask)
{
    uint8_t global = 0, slots = 0, calibration = 0;
    uint8_t last = 3;
    if (mask >= RESET_WITH_PAIRING) {
        global = slots = 1;
        if (__builtin_expect_with_probability(mask == RESET_WITH_CALIBRATION, 1, 0.25))
            calibration = 1;
        else if (mask == RESET_WITH_PAIRING)
            last = 7;
    } else if (mask == RESET_GLOBAL) {
        global = 1;
    } else if (__builtin_expect(mask < 4, 1)) {
        uint8_t lighting = KEY_LIGHTING + mask;
        cache_cancel(mask);
        /* The single-slot path clears lighting writes with a conditional store. */
        for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
            PendingWrite *p = &manager.pending[i];
            if (__builtin_expect_with_probability(p->active != 0, 1, 0.6) &&
                __builtin_expect(p->key == lighting, 0))
                p->active = 0;
        }
        cancel_write(KEY_AUDIO + mask);
        delete_profile(KEY_MAPPING + mask, lighting, KEY_AUDIO + mask);
    } else {
        return;
    }

    if (global) {
        cancel_write(KEY_GLOBAL);
        delete_blob(KEY_GLOBAL);
        reset_record(KEY_GLOBAL, &config.global, sizeof(config.global));
    }
    if (slots) {
        /* The pairing reset also clears the four additional profile slots. */
        for (uint8_t i = 0; i <= last; ++i)
            reset_slot(i);
    }
    if (calibration) {
        cancel_write(KEY_STICKS);
        cancel_write(KEY_IMU);
        delete_blob(KEY_STICKS);
        delete_blob(KEY_IMU);
        load_calibration();
    }

    uint8_t slot = config.slot < 4 ? config.slot : 0;
    config.slot = slot;
    cache_invalidate();
    cache_select(slot);
    load_lighting(slot);
    RecordId key = KEY_AUDIO + slot;
    if (load_record(key, &haptics, sizeof(haptics)) || haptics.version != 2)
        reset_record(key, &haptics, sizeof(haptics));
    refresh_haptics(0xff);
}

uint16_t get_snapshot(uint8_t kind, uint8_t *out, uint16_t capacity)
{
    return read_current(kind, out, capacity);
}

uint8_t set_snapshot(uint8_t kind, const uint8_t *data, uint16_t size, uint16_t delay)
{
    if (!data || !size)
        return 1;
    if (kind == CURRENT_MAPPING) {
        if (cache_replace(data, size))
            return 1;
        queue_cached_mapping();
        cache_schedule(cache_slot(), delay);
        notify_mapping();
        return 0;
    }
    if (kind == CURRENT_LIGHTING) {
        uint8_t slot = config.slot;
        if (size > 256)
            return 1;
        set_lighting(data, size);
        post_link_ready();
        if (delay != NO_SAVE)
            schedule_write(KEY_LIGHTING + slot, data, size, delay);
        return 0;
    }
    return 1;
}
