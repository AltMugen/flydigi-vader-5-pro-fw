#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include "input/inputs.h"
#include "system/mode_switch.h"
#include "system/reboot.h"
#include "system/service_sequence.h"

void power_init(void);
void power_update(Inputs *inputs);
void power_idle(void);
void power_normal(void);
/* Silences the grip motors and gives the display board time to wake. */
void stop_effects(void);

uint8_t companion_powered(void);
uint8_t controller_inactive(void);

#endif
