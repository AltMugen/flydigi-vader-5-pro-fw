#ifndef MAIN_CHANGES_H
#define MAIN_CHANGES_H

#include "records.h"
#include "system/settings.h"

typedef enum {
    READ_RECORD,
    SELECT_SLOT,
    RESET_CONFIG,
    EDIT_MAPPING,
    PAIR_RADIO,
    SET_MODE,
    SWITCH_MODE,
    SET_TRIGGER_PROFILE
} ChangeOp;

typedef struct {
    ChangeOp operation;
    RecordId key;
    void *data;
    uint16_t size;
    uint8_t reserved[10]; /* Unused by the operations in this build. */
    uint8_t source, value, flags;
    LocalEdit edit;
} Change;

_Static_assert(sizeof(Change) == 28, "settings queue entry");

int enqueue_change(const Change *change);
void reset_config(uint8_t mask);
void flush_changes(void);
void process_config_requests(void);

#endif
