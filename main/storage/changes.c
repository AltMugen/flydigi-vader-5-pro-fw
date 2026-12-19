#include "changes.h"
#include "protocol/log.h"
#include <string.h>

static uint8_t save_type, save_key, save_pending;
static uint8_t reset_mask, reset_pending;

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
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = EDIT_MAPPING;
    change.edit = *edit;
    enqueue_change(&change);
}

void request_pairing(uint8_t radio, uint8_t state)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = PAIR_RADIO;
    change.source = radio;
    change.value = state;
    enqueue_change(&change);
}

void request_mode(uint8_t mode)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = SET_MODE;
    change.value = mode;
    enqueue_change(&change);
}

void queue_mode_switch(uint8_t mode)
{
    Change change;
    memset(&change, 0, sizeof(change));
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
