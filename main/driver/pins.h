#ifndef MAIN_PINS_H
#define MAIN_PINS_H

#include <stdint.h>

/* What set_pin_mode() takes. The names are misleading: PIN_STATE_SLEEP and
 * PIN_STATE_IDLE both raise the PIN_STANDBY outputs for a working controller,
 * and PIN_STATE_ACTIVE cuts the board's power and lowers them. */
typedef enum { PIN_STATE_SLEEP, PIN_STATE_IDLE, PIN_STATE_ACTIVE, PIN_STATE_COUNT } PinState;

void pins_init(void);
void pins_active(void);
void pins_sleep(void);
void pins_idle(void);
void wake_pin_init(void);
void arm_wake_pin(void);
void enter_standby(void);
/* A value past the enumeration leaves the pins as they are. */
void set_pin_mode(PinState mode);

#endif
