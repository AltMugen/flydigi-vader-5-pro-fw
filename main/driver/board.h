#ifndef MAIN_BOARD_H
#define MAIN_BOARD_H

#include "base/sampling.h"
#include <stdint.h>

typedef enum {
    RESET_PIN,
    RESET_POWER,
    RESET_SOFTWARE,
    RESET_IWDG,
    RESET_WWDG,
    RESET_WAKE,
    RESET_UNKNOWN
} ResetReason;

/* What set_power_mode() takes: the levels of PIN_POWER_MODE_0 and
 * PIN_POWER_MODE_1, in that order. What each pair means to the radio chip is
 * not known. The comments say what asks for it. */
typedef enum {
    RADIO_POWER_LOW_LOW = 0,     /* wired and dongle outputs, radio update */
    RADIO_POWER_HIGH_HIGH = 1,   /* update of this processor */
    RADIO_POWER_HIGH_HIGH_2 = 2, /* the same levels as 1; nothing asks for it */
    RADIO_POWER_LOW_HIGH = 3     /* Bluetooth and Switch outputs, power off */
} RadioPower;

void board_adc_init(void);
void adc_start(void);
void storage_init(void);
void board_pins_init(void);
/* Takes a RadioPower. Any other value acts as RADIO_POWER_LOW_HIGH. */
void set_power_mode(uint8_t mode);
void set_board_power(uint8_t enabled);
void board_power_off(void);
void set_usb_route(uint8_t enabled);
void pins_power_down(void);
void pins_standby(void);
void board_wake(void);
void hardware_init(void);
void read_uid(uint32_t uid[3]);
ResetReason reset_reason(void);
void board_reset(void);
void watchdog_init(void);
void watchdog_feed(void);
void board_pwm_init(void);

void board_transfer(uint8_t *tx, uint8_t *rx, uint16_t size);
void board_receive(uint8_t *rx, uint16_t size, uint8_t slow);
void board_transfer_slow(uint8_t *tx, uint8_t *rx, uint16_t size);
void board_spi_init(void);
void serial_write(uint8_t port, const uint8_t *bytes, uint32_t size, uint8_t flags);
void serial_write_half_duplex(const uint8_t *bytes, uint32_t size, uint8_t flags);
void serial_init(void);
void board_usb_init(void);

#endif
