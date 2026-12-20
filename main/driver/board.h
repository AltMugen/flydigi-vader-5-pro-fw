#ifndef MAIN_BOARD_H
#define MAIN_BOARD_H

#include "base/sampling.h"
#include "driver/power_pins.h"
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

void board_adc_init(void);
void adc_start(void);
void storage_init(void);
void board_pins_init(void);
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
