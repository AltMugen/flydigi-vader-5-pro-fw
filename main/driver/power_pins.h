#ifndef MAIN_POWER_PINS_H
#define MAIN_POWER_PINS_H

#include <stdint.h>

/* The outputs that power the display board, tell the radio chip its power
 * mode and route the USB lines. */

/* What set_power_mode() takes: the levels of PIN_POWER_MODE_0 and
 * PIN_POWER_MODE_1, in that order. What each pair means to the radio chip is
 * not known. The comments say what asks for it. */
typedef enum {
    RADIO_POWER_LOW_LOW = 0,     /* wired and dongle outputs, radio update */
    RADIO_POWER_HIGH_HIGH = 1,   /* update of this processor */
    RADIO_POWER_HIGH_HIGH_2 = 2, /* the same levels as 1; nothing asks for it */
    RADIO_POWER_LOW_HIGH = 3     /* Bluetooth and Switch outputs, power off */
} RadioPower;

/* Takes a RadioPower. Any other value acts as RADIO_POWER_LOW_HIGH. */
void set_power_mode(uint8_t mode);
void set_board_power(uint8_t enabled);
void board_power_off(void);
void set_usb_route(uint8_t enabled);
void pins_power_down(void);
void pins_standby(void);

#endif
