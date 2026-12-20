#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include <stdint.h>

/* Defined in companion_power.c, which has no header of its own yet. */
uint8_t companion_powered(void);
uint8_t controller_inactive(void);

#endif
