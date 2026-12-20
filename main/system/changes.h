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

enum { CHANGE_CAPACITY = 16 };

/* Commands enqueue changes. The device task applies them in FIFO order. */
typedef struct {
    Change queue[CHANGE_CAPACITY];
    uint8_t read, write, count;
    bool loading;
} SettingsManager;

int enqueue_change(const Change *change);
void reset_config(uint8_t mask);
void flush_changes(void);
void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void process_config_requests(void);

/* Shared by the files of the settings manager. */
void enqueue_mapping(void);
void local_edit_init(void);
void edit_mapping(const LocalEdit *edit);
const GyroRecord *published_gyro(void);

#endif
