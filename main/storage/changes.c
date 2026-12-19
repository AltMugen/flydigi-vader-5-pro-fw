#include "changes.h"
#include "cache.h"
#include "current.h"
#include "records.h"
#include "state.h"
#include "protocol/log.h"
#include <stddef.h>

static uint8_t save_type, save_key, save_pending;
static uint8_t reset_mask, reset_pending;

static PendingWrite *find_write(uint8_t key)
{
    PendingWrite *empty = NULL;
    for (int i = 0; i < WRITE_CAPACITY; ++i) {
        if (manager.pending[i].active) {
            if (manager.pending[i].key == key)
                return &manager.pending[i];
        } else if (!empty) {
            empty = &manager.pending[i];
        }
    }
    return empty;
}

void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    PendingWrite *entry = find_write(key);
    if (!entry)
        return;
    entry->key = key;
    entry->active = 1;
    entry->delay = delay;

    /* Repeated changes refresh the timer. Save the live profile at expiry. */
    if (key >= KEY_LIGHTING && key < KEY_SLOT) {
        entry->data = lighting_data();
        entry->size = lighting_size();
        return;
    }
    switch (key) {
    case KEY_STICKS:
    case KEY_FACTORY_STICKS:
        entry->data = &sticks;
        entry->size = sizeof(sticks);
        break;
    case KEY_MODE:
        entry->data = &config.mode;
        entry->size = sizeof(config.mode);
        break;
    case KEY_GLOBAL:
        entry->data = &config.global;
        entry->size = sizeof(config.global);
        break;
    case KEY_SLOT:
        entry->data = &config.slot;
        entry->size = sizeof(config.slot);
        break;
    case KEY_AUDIO ... KEY_MODE - 1:
        entry->data = &haptics;
        entry->size = sizeof(haptics);
        break;
    default:
        entry->data = data;
        entry->size = size;
    }
}

void request_slot(uint8_t source, uint8_t slot)
{
    Change change = {0};
    change.operation = SELECT_SLOT;
    change.source = source;
    change.value = slot;
    enqueue_change(&change);
}

void request_reset(uint8_t mask)
{
    Change change = {0};
    change.operation = RESET_CONFIG;
    change.value = mask;
    enqueue_change(&change);
}

void set_trigger_type(uint8_t side, uint8_t type)
{
    if (side > 1 || type > 5)
        return;
    if (haptics.presets[side].type == type)
        return;
    haptics.presets[side].type = type;
    update_record(KEY_AUDIO + config.slot, &haptics, sizeof(haptics), 0);
    refresh_haptics(1);
}

void flush_changes(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &manager.pending[i];
        if (p->active) {
            save_record(p->key, p->data, p->size);
            p->active = 0;
        }
    }
    if (cache_dirty())
        cache_schedule(cache_slot(), 0);
}

void request_save(uint8_t type, uint8_t key)
{
    save_type = type;
    save_key = key;
    save_pending = 1;
}

void request_config_reset(uint8_t mask)
{
    reset_mask = mask;
    reset_pending = 1;
}

uint8_t settings_busy(void)
{
    return save_pending || reset_pending;
}

void request_edit(const LocalEdit *edit)
{
    if (!edit)
        return;
    Change change = {0};
    change.operation = EDIT_MAPPING;
    change.edit = *edit;
    enqueue_change(&change);
}

void request_pairing(uint8_t radio, uint8_t state)
{
    Change change = {0};
    change.operation = PAIR_RADIO;
    change.source = radio;
    change.value = state;
    enqueue_change(&change);
}

void request_mode(uint8_t mode)
{
    Change change = {0};
    change.operation = SET_MODE;
    change.value = mode;
    enqueue_change(&change);
}

void queue_mode_switch(uint8_t mode)
{
    Change change = {0};
    change.operation = SWITCH_MODE;
    change.value = mode;
    enqueue_change(&change);
}

void process_config_requests(void)
{
    if (save_pending) {
        /* A7 echoes the requested ID in the log but flushes all pending writes. */
        uint8_t type = save_type;
        uint8_t key = save_key;
        save_pending = 0;
        flush_changes();
        trace_log("CFG save t=%u id=%02X ok", type, key);
    }
    if (reset_pending) {
        uint8_t mask = reset_mask;
        reset_pending = 0;
        reset_config(mask);
        trace_log("CFG rst %02X ok", mask);
    }
}
