#ifndef MAIN_PERIPHERALS_H
#define MAIN_PERIPHERALS_H

#include <stdint.h>

/* The motors' PWM timers and the exchange with the display board, under the
 * names the application calls them by. board_imu_init() and
 * board_imu_sample(), which peripherals.c also defines, are declared in
 * base/sampling.h. */

void board_pwm_init(void);

/* tx and rx have the same size. */
void board_transfer(uint8_t *tx, uint8_t *rx, uint16_t size);
void board_transfer_slow(uint8_t *tx, uint8_t *rx, uint16_t size);
void board_receive(uint8_t *rx, uint16_t size, uint8_t slow);

#endif
