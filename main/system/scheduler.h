#ifndef MAIN_SCHEDULER_H
#define MAIN_SCHEDULER_H

#include <stdint.h>

enum { STAGE_NORMAL, STAGE_SEQUENCE, STAGE_FACTORY };

void scheduler_bind(void);
void scheduler_init(void);
void scheduler_step(void);
void scheduler_run(void);
void set_startup_stage(uint8_t stage);
void start_power_sequence(uint8_t stage, uint8_t sequence);
uint8_t startup_stage(void);

#endif
