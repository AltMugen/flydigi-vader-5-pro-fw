#ifndef MAIN_CHANGE_QUEUE_H
#define MAIN_CHANGE_QUEUE_H

#include "system/local_edit.h"
#include "system/modes.h"
#include <stdbool.h>
#include <stdint.h>

/* Changes to the settings that a command or a gesture asks for and
 * device_update() carries out, in the order they were asked for. */

/* Numbered from 1: the factory image had a record read as operation 0, which
 * nothing queued. */
typedef enum {
    SELECT_SLOT = 1,
    RESET_SETTINGS,
    EDIT_MAPPING,
    PAIR_RADIO,
    SET_MODE,
    SWITCH_MODE,
    SELECT_HOST_SLOT /* A2 requires a completion result */
} ChangeOp;

typedef struct {
    ChangeOp operation;
    uint8_t source, value; /* what they mean depends on the operation */
    LocalEdit edit;        /* EDIT_MAPPING only */
} Change;

enum { CHANGE_CAPACITY = 16 };

/* The queue's state; named here for the tests, which read it. */
typedef struct {
    Change entries[CHANGE_CAPACITY];
    uint8_t read, write, count;
} ChangeQueue;

void change_queue_init(void);
/* Takes the oldest change out. False when there is none. */
bool change_queue_take(Change *change);

/* A request that finds the queue full is dropped. request_mode() is the
 * user's choice and is saved; request_mode_switch() follows the slide switch
 * and is not. */
void request_slot(uint8_t source, uint8_t slot);
/* Unlike gestures, a host request must know whether it was queued. */
bool request_host_slot(uint8_t slot);
void request_reset(ResetMask mask);
void request_edit(const LocalEdit *edit);
void request_mode(ConnectionMode mode);
void request_mode_switch(ConnectionMode mode);
void request_pairing(Transport transport, LinkStatus link);

#endif
