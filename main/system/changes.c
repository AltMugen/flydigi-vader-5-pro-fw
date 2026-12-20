#include "changes.h"
#include "base/trace.h"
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

/* A change that finds the queue full is dropped. */
static void enqueue(ChangeOp operation, uint8_t source, uint8_t value)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = operation;
    change.source = source;
    change.value = value;
    enqueue_change(&change);
}

void request_slot(uint8_t source, uint8_t slot)
{
    enqueue(SELECT_SLOT, source, slot);
}

void request_reset(uint8_t mask)
{
    enqueue(RESET_CONFIG, 0, mask);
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
    enqueue(PAIR_RADIO, radio, state);
}

void request_mode(uint8_t mode)
{
    enqueue(SET_MODE, 0, mode);
}

void queue_mode_switch(uint8_t mode)
{
    enqueue(SWITCH_MODE, 0, mode);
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
