#ifndef MAIN_PINS_H
#define MAIN_PINS_H

#include <stdint.h>

uint8_t pin_status(void);
void pins_init(void);
void pins_active(void);
void pins_sleep(void);
void pins_idle(void);
void wake_pin_init(void);
void arm_wake_pin(void);
void enter_standby(void);
void set_pin_mode(uint8_t mode);

#endif
