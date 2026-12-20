#ifndef MAIN_BOARD_H
#define MAIN_BOARD_H

/* What board.c defines, apart from the readers that base/sampling.h declares.
 * This header used to declare the rest of the board as well, and the files
 * outside driver/ still include it for that, so it includes the headers that
 * took those declarations over. */

#include "base/sampling.h"
#include "driver/hardware.h"
#include "driver/peripherals.h"
#include "driver/power_pins.h"
#include "driver/reset.h"
#include <stdint.h>

void adc_start(void);
/* Stops the PWM of both grip motors. */
void board_wake(void);

#endif
