#ifndef MAIN_CHANGES_H
#define MAIN_CHANGES_H

#include "records.h"
#include "system/settings.h"

enum {
    READ_RECORD, SELECT_SLOT, RESET_CONFIG, EDIT_MAPPING, PAIR_RADIO,
    SET_MODE, SWITCH_MODE, SET_TRIGGER_PROFILE
};

enum { RESET_GLOBAL = 0x80, RESET_WITH_PAIRING = 0xfd,
       RESET_PROFILES = 0xfe, RESET_WITH_CALIBRATION = 0xff };

typedef struct {
    uint8_t operation;
    RecordId key;
    void *data;
    uint16_t size;
    uint8_t reserved[10];
    uint8_t source, value, flags;
    LocalEdit edit;
} Change;

typedef struct {
    uint8_t key;
    const void *data;
    uint16_t size, delay;
    uint8_t active;
} PendingWrite;

enum { CHANGE_CAPACITY = 16, WRITE_CAPACITY = 8 };

typedef struct {
    Change queue[CHANGE_CAPACITY];
    uint8_t read, write, count;
    PendingWrite pending[WRITE_CAPACITY];
    uint8_t loading;
} SettingsManager;

_Static_assert(sizeof(SettingsManager) == 584, "configuration queues");

extern SettingsManager manager;
extern uint8_t mapping_pending, mapping_failed, saved_targets[8];

int enqueue_change(const Change *change);
void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void reset_config(uint8_t mask);
void flush_changes(void);
void process_config_requests(void);

#endif
