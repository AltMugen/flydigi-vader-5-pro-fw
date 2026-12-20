#ifndef MAIN_POWER_MODES_H
#define MAIN_POWER_MODES_H

#include "input/inputs.h"

/* SEQUENCE_WAIT does nothing until the timeout restarts the controller. Nothing
 * starts SEQUENCE_WAKE. */
enum {
    SEQUENCE_NONE,
    SEQUENCE_WAIT,
    SEQUENCE_RADIO_UPDATE,
    SEQUENCE_MAIN_UPDATE,
    SEQUENCE_WAKE,
    SEQUENCE_OFF
};
enum { SEQ_IDLE, SEQ_BEGIN, SEQ_WAIT, SEQ_COMPLETE, SEQ_EXIT };

typedef struct {
    void (*prepare)(void);
    void (*enter)(void);
    int (*poll)(void);
    uint8_t restart;
} PowerMode;

void sequence_stage_init(void);
uint8_t sequence_stage(void);
void set_sequence_stage(uint8_t next);
void sequence_mode_init(void);
uint8_t sequence_mode(void);
void set_sequence_mode(uint8_t next);
const PowerMode *power_mode(uint8_t index);

void begin_radio_update(void);
void begin_main_update(void);
void select_wake(void);
void select_off(void);
void enter_shutdown(void);
int shutdown_poll(void);
int wake_poll(void);
int radio_update_poll(void);
void reset_power_poll(void);
int sequence_timed_out(void);
int poll_sequence(void);

void sequence_init(void);
void sequence_begin(uint8_t mode);
void sequence_end(void);
void sequence_update(void);

/* Bits of sequence_outputs(): what the scheduler keeps running beside the
 * sequence itself. */
enum {
    SEQUENCE_RUNS = 1,            /* the scheduler does not read this one */
    SEQUENCE_KEEPS_PROTOCOL = 2,  /* protocol_update() and reports_update() */
    SEQUENCE_KEEPS_COMPANION = 4, /* companion_reports_update(); no sequence asks for it */
    SEQUENCE_KEEPS_REPORTS = 8,   /* reports_update() alone */
};
uint8_t sequence_outputs(void);

#endif
