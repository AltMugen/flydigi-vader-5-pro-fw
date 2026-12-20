#ifndef MAIN_HARDWARE_H
#define MAIN_HARDWARE_H

#include <stdint.h>

/* Brings up the clocks, the serial ports, USB, the pins, the storage, the
 * PWM timers, SPI and the ADC, in that order. */
void hardware_init(void);
/* Copies the 96-bit unique ID of the processor. */
void read_uid(uint32_t uid[3]);
/* Starts the independent watchdog with a period of one second. */
void watchdog_init(void);
void watchdog_feed(void);

#endif
