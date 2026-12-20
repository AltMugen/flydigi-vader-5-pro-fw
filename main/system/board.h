#ifndef MAIN_BOARD_H
#define MAIN_BOARD_H

#include <stdint.h>

typedef struct {
    uint16_t lx, ly, rx, ry, lt, rt;
} RawAxes;

typedef struct {
    uint32_t level[4];
} ButtonPins;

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
void read_axes(RawAxes *axes);
uint16_t read_battery(void);
void storage_init(void);
void read_buttons(ButtonPins *pins);
uint8_t read_mode_switch(void);
void board_pins_init(void);
void set_power_mode(uint8_t mode);
void set_board_power(uint8_t enabled);
void board_power_off(void);
void set_usb_route(uint8_t enabled);
void pins_power_down(void);
void pins_standby(void);
int board_pin_status(void);
void board_wake(void);
void hardware_init(void);
void read_uid(uint32_t uid[3]);
ResetReason reset_reason(void);
void board_reset(void);
void watchdog_init(void);
void watchdog_feed(void);
int board_imu_init(void);
int board_imu_sample(int16_t accel[3], int16_t gyro[3]);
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
