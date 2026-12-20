#ifndef MAIN_CHANGES_H
#define MAIN_CHANGES_H

#include "settings.h"
#include "input/calibration.h"
#include "storage/records.h"
#include <stdbool.h>

/* Numbered from 1: the factory image had a record read as operation 0, which
 * nothing queued. */
typedef enum {
    SELECT_SLOT = 1,
    RESET_CONFIG,
    EDIT_MAPPING,
    PAIR_RADIO,
    SET_MODE,
    SWITCH_MODE,
    SET_TRIGGER_PROFILE
} ChangeOp;

typedef struct {
    ChangeOp operation;
    uint8_t source, value; /* what they mean depends on the operation */
    LocalEdit edit;        /* EDIT_MAPPING only */
} Change;

typedef struct {
    RecordId key;
    const void *data;
    uint16_t size, delay;
    uint8_t active;
} PendingWrite;

enum { CHANGE_CAPACITY = 16, WRITE_CAPACITY = 8 };

/* Commands enqueue changes. The device task applies them in FIFO order and
 * coalesces delayed flash writes by key. */
typedef struct {
    Change queue[CHANGE_CAPACITY];
    uint8_t read, write, count;
    PendingWrite pending[WRITE_CAPACITY];
    bool loading;
} SettingsManager;

int enqueue_change(const Change *change);
void reset_config(uint8_t mask);
void flush_changes(void);
void process_config_requests(void);

/* Shared by the files of the settings manager. */
void enqueue_mapping(void);
void local_edit_init(void);
void edit_mapping(const LocalEdit *edit);
const GyroRecord *published_gyro(void);

#endif
