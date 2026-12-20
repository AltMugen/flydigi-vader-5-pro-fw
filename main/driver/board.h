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
void storage_init(void);
/* Stops the PWM of both grip motors. */
void board_wake(void);

/* Provided by the app, in system/serial.c. hardware_init() calls the two
 * init functions. */
void serial_init(void);
void board_usb_init(void);
void serial_write(uint8_t port, const uint8_t *bytes, uint32_t size, uint8_t flags);
void serial_write_half_duplex(const uint8_t *bytes, uint32_t size, uint8_t flags);

#endif
