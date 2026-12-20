#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include "system/mode_switch.h"
#include "system/power_state.h"
#include "system/reboot.h"
#include "system/service_sequence.h"

uint8_t companion_powered(void);
uint8_t controller_inactive(void);

#endif
