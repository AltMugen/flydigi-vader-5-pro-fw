#ifndef MAIN_POWER_PINS_H
#define MAIN_POWER_PINS_H

#include <stdbool.h>

/* The outputs that power the display board, and three that go with the mode
 * and whose names are guesses, see driver/board_pins.h. */

/* What set_power_mode() takes: the levels of PIN_POWER_MODE_0 and
 * PIN_POWER_MODE_1, in that order. The comments say what asks for each pair.
 * Nothing shows that they are a power mode of the radio chip. In each pair the
 * USB cable is needed by another part, by the radio chip, by this processor
 * and perhaps by the display board, so they may switch the USB lines. */
typedef enum {
    RADIO_POWER_LOW_LOW = 0,   /* wired and dongle outputs, radio update */
    RADIO_POWER_HIGH_HIGH = 1, /* update of this processor */
    RADIO_POWER_LOW_HIGH = 3   /* Bluetooth and Switch outputs, SERVICE_POWER_OFF */
} RadioPower;

/* A value past the enumeration acts as RADIO_POWER_LOW_HIGH. */
void set_power_mode(RadioPower mode);
void set_board_power(bool enabled);
void set_usb_route(bool enabled);
void pins_power_down(void);
void pins_standby(void);

#endif
