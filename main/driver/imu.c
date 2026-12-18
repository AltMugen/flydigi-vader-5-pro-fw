#include "imu.h"
#include "delay.h"
#include "spi.h"
#include <stm32f10x_gpio.h>

enum {
    REG_ID = 0x01,
    REG_STATUS = 0x0b,
    REG_ACCEL_CONFIG = 0x40,
    REG_ACCEL_RANGE = 0x41,
    REG_GYRO_CONFIG = 0x42,
    REG_GYRO_RANGE = 0x43,
    REG_POWER = 0x7d,
    REG_BANK = 0x7f,
    READ = 0x80,
};

static inline void select_imu(void)
{
    GPIOC->ODR &= ~GPIO_Pin_13;
}

static inline void release_imu(void)
{
    GPIOC->ODR |= GPIO_Pin_13;
}

/* spi_command exchanges bytes in place. Keep the address and value
 * separate, as the sensor uses one chip-select window for both. */
static inline void write_reg(uint8_t reg, uint8_t value)
{
    select_imu();
    spi_command(&reg, 1);
    spi_command(&value, 1);
    release_imu();
}

static inline void read_reg(uint8_t reg, uint8_t *value)
{
    uint8_t command = reg | READ;
    select_imu();
    spi_read_register(&command, 1, value, 1);
    release_imu();
}

uint8_t imu_identify(void)
{
    uint8_t id = 0;
    write_reg(REG_BANK, 0);
    delay_ms(10);
    read_reg(REG_ID, &id);
    return id == 0x6a;
}

uint8_t imu_power_down(void)
{
    uint8_t power = 0xff;
    write_reg(REG_BANK, 0);
    delay_ms(20);
    write_reg(REG_POWER, 0);
    delay_ms(200);
    read_reg(REG_POWER, &power);
    return power == 0;
}

uint8_t imu_configure(void)
{
    uint8_t value = 0;
    write_reg(REG_BANK, 0);
    delay_ms(1);
    write_reg(0x4a, 0x66);
    delay_ms(1);
    write_reg(REG_BANK, 0x83);
    delay_ms(1);
    write_reg(0x6f, 0x04);
    delay_ms(1);
    write_reg(REG_BANK, 0);
    delay_ms(1);
    write_reg(0x4a, 0);
    delay_ms(1);

    if (imu_identify() == 1 && imu_power_down() == 1) {
        write_reg(REG_BANK, 0);
        delay_ms(1);
        write_reg(REG_POWER, 6);
        delay_ms(10);
        write_reg(REG_ACCEL_CONFIG, 0x8a);
        write_reg(REG_ACCEL_RANGE, 1);
        write_reg(REG_GYRO_CONFIG, 0xca);
        write_reg(REG_GYRO_RANGE, 2);
        write_reg(0x05, 0x50);
        write_reg(0x08, 0x05);

        read_reg(0x06, &value);
        value &= ~0x20;
        write_reg(0x06, value);
        read_reg(0x05, &value);
        value |= 0x10;
        write_reg(0x05, value);

        write_reg(REG_BANK, 0x8c);
        delay_ms(1);
        read_reg(0x30, &value);
        value &= ~3;
        write_reg(0x30, value);
        write_reg(REG_BANK, 0);
        delay_ms(1);
        return 1;
    }
    return 0;
}
