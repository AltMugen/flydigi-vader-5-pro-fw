#include "imu.h"
#include "delay.h"
#include "spi.h"
#include <stm32f10x_gpio.h>
#include <string.h>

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
    MOTION_READY = 0x03,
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

typedef struct {
    uint8_t missed;
    uint8_t decaying;
    int16_t gyro[3];
} Recovery;

static int16_t last_accel[3];
static int16_t last_gyro[3];
static uint8_t initialized;
static Recovery recovery;

static inline int16_t sample(const uint8_t *p)
{
    return (int16_t)((p[0] << 8) | p[1]);
}

static inline void save_motion(const int16_t *accel, const int16_t *gyro)
{
    recovery.missed = 0;
    recovery.decaying = 0;
    memcpy(last_accel, accel, sizeof last_accel);
    memcpy(last_gyro, gyro, sizeof last_gyro);
}

/* After six missed samples the gyro ramps toward zero, while the
 * accelerometer continues to report the last accepted reading. */
static inline void hold_motion(int16_t *accel, int16_t *gyro)
{
    if (recovery.missed < 6) {
        ++recovery.missed;
        memcpy(accel, last_accel, sizeof last_accel);
        memcpy(gyro, last_gyro, sizeof last_gyro);
    } else {
        if (!recovery.decaying) {
            recovery.decaying = 1;
            memcpy(recovery.gyro, last_gyro, sizeof last_gyro);
        }
        for (uint8_t i = 0; i < 3; ++i) {
            int16_t value = recovery.gyro[i];
            if (value > 0)
                recovery.gyro[i] = (int16_t)(recovery.gyro[i] - (value > 300 ? 300 : value));
            else if (value < 0)
                recovery.gyro[i] = (int16_t)(recovery.gyro[i] + (value < -300 ? 300 : -value));
        }
        memcpy(accel, last_accel, sizeof last_accel);
        memcpy(gyro, recovery.gyro, sizeof last_gyro);
        memcpy(last_gyro, recovery.gyro, sizeof last_gyro);
    }
}

static int check_delta(int delta, int limit)
{
    if (delta > limit || delta < -limit)
        return -1;
    return 0;
}

static int decode_motion(const uint8_t *raw, int16_t *accel, int16_t *gyro)
{
    enum { VALID, NOT_READY, GYRO_SPIKE, ACCEL_SPIKE };
    int error = VALID;

    if ((raw[0] & MOTION_READY) == MOTION_READY) {
        accel[0] = (int16_t)(sample(raw + 1) / 2);
        accel[1] = (int16_t)(sample(raw + 3) / 2);
        accel[2] = (int16_t)(sample(raw + 5) / 2);
        gyro[0] = (int16_t)(sample(raw + 7) / 4);
        gyro[1] = (int16_t)(sample(raw + 9) / 4);
        gyro[2] = (int16_t)(sample(raw + 11) / 4);
    } else {
        error = NOT_READY;
    }

    if (error == VALID && initialized) {
        for (uint8_t i = 0; i < 3; ++i) {
            int delta = gyro[i] - last_gyro[i];
            if (check_delta(delta, 1200) < 0) {
                error = GYRO_SPIKE;
                break;
            }
        }
        for (uint8_t i = 0; i < 3; ++i) {
            int delta = accel[i] - last_accel[i];
            if (check_delta(delta, 6000) < 0) {
                error = ACCEL_SPIKE;
                break;
            }
        }
    } else {
        initialized = 1;
    }

    return error;
}

void imu_read(int16_t accel[3], int16_t gyro[3])
{
    uint8_t command = REG_STATUS | READ;
    uint8_t raw[13];
    select_imu();
    spi_read_register(&command, 1, raw, sizeof raw);
    release_imu();

    if (decode_motion(raw, accel, gyro) > 0)
        hold_motion(accel, gyro);
    else
        save_motion(accel, gyro);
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
