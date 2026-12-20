#ifndef MAIN_PINS_H
#define MAIN_PINS_H

#include <stdint.h>

/* What set_pin_mode() takes. */
typedef enum { PIN_STATE_SLEEP, PIN_STATE_IDLE, PIN_STATE_ACTIVE, PIN_STATE_COUNT } PinState;

void pins_init(void);
void pins_active(void);
void pins_sleep(void);
void pins_idle(void);
void wake_pin_init(void);
void arm_wake_pin(void);
void enter_standby(void);
/* Takes a PinState. Any other value leaves the pins as they are. */
void set_pin_mode(uint8_t mode);

#endif
