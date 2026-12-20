#ifndef MAIN_SCHEDULER_H
#define MAIN_SCHEDULER_H

#include "system/modes.h"
#include <stdint.h>

void scheduler_bind(void);
void scheduler_step(void);
void scheduler_run(void);
void set_startup_stage(uint8_t next);
void start_power_sequence(uint8_t next, uint8_t sequence);
uint8_t startup_stage(void);

#endif
