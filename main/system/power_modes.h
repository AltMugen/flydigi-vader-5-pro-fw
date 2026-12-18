#ifndef MAIN_POWER_MODES_H
#define MAIN_POWER_MODES_H

#include "input/inputs.h"

enum { MODE_NONE, MODE_RESERVED, MODE_SUSPEND, MODE_LOW_POWER, MODE_WAKE, MODE_OFF };
enum { SEQ_IDLE, SEQ_BEGIN, SEQ_WAIT, SEQ_COMPLETE, SEQ_EXIT };

typedef struct {
    void (*prepare)(void);
    void (*enter)(void);
    int (*poll)(void);
    uint8_t restart;
} PowerMode;

void sequence_stage_init(void);
uint8_t sequence_stage(void);
void set_sequence_stage(uint8_t stage);
void sequence_mode_init(void);
uint8_t sequence_mode(void);
void set_sequence_mode(uint8_t mode);
const PowerMode *power_mode(uint8_t mode);

void enter_suspend(void);
void select_low_power(void);
void select_wake(void);
void select_off(void);
void enter_shutdown(void);
int shutdown_poll(void);
int wake_poll(void);
int suspend_poll(void);
void reset_power_poll(void);
int sequence_timed_out(void);
int poll_sequence(void);

void start_power_sequence(uint8_t stage, uint8_t mode);
void sequence_init(void);
void sequence_begin(uint8_t mode);
void sequence_end(void);
void sequence_update(Inputs *inputs);
uint8_t sequence_outputs(void);

#endif
