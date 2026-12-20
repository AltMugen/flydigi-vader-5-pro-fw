#include "driver/peripherals.h"
#include "base/sampling.h"
#include "driver/imu.h"
#include "driver/pwm.h"
#include "driver/display_bus.h"
#include "driver/board_pins.h"
#include <stm32f10x_gpio.h>

int board_imu_init(void)
{
    return imu_configure() == 0;
}

int board_imu_sample(int16_t accel[3], int16_t gyro[3])
{
    if (!accel || !gyro)
        return 2;
    imu_read(accel, gyro);
    return 0;
}

void board_pwm_init(void)
{
    pwm_tim1_init(200);
    pwm_tim4_init(200);
    pwm_start(PWM_GRIP_LEFT, 0);
    pwm_start(PWM_GRIP_RIGHT, 0);
    pwm_stop(PWM_TRIGGER_RIGHT);
    pwm_stop(PWM_TRIGGER_LEFT);
    GPIO_WriteBit(PIN_STANDBY_0, Bit_SET);
}

void board_transfer(uint8_t *tx, uint8_t *rx, uint16_t size)
{
    display_bus_transfer(tx, size, rx, size);
}

void board_receive(uint8_t *rx, uint16_t size, uint8_t slow)
{
    display_bus_receive(rx, size, slow);
}

void board_transfer_slow(uint8_t *tx, uint8_t *rx, uint16_t size)
{
    display_bus_transfer_slow(tx, size, rx, size);
}
