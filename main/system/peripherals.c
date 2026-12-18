#include "board.h"
#include "driver/imu.h"
#include "driver/pwm.h"
#include "driver/motors.h"
#include "driver/spi.h"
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
    pwm_start(2, 0, 0);
    pwm_start(3, 0, 0);
    pwm_stop(1);
    pwm_stop(0);
    GPIO_WriteBit(GPIOC, GPIO_Pin_15, Bit_SET);
}

void board_transfer(uint8_t *tx, uint8_t *rx, uint16_t size)
{
    spi_transfer(tx, size, rx, size);
}

void board_receive(uint8_t *rx, uint16_t size, uint8_t slow)
{
    spi_receive(rx, size, slow);
}

void board_transfer_slow(uint8_t *tx, uint8_t *rx, uint16_t size)
{
    spi_transfer_slow(tx, size, rx, size);
}

void drive_grips(uint8_t left, uint8_t right)
{
    pwm_start(2, 0, left);
    pwm_start(3, 0, right);
}
