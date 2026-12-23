#include "driver/imu.h"
#include "base/clock.h"
#include "base/ram_code.h"
#include "driver/spi.h"
#include <stm32f10x_gpio.h>
#include <stdbool.h>
#include <string.h>

/* The motion sensor is a Silan SC7I22: the identity, the data, range and power
 * registers and the place of COM_CFG match it. No datasheet was at hand; the
 * names come from what is published about it and from a driver of the closely
 * related SC7U22. */
enum {
    REG_ID = 0x01,
    REG_COM_CONFIG = 0x05, /* COM_CFG */
    REG_STATUS = 0x0b,     /* The six axes follow it, high byte first. */
    REG_ACCEL_CONFIG = 0x40,
    REG_ACCEL_RANGE = 0x41,
    REG_GYRO_CONFIG = 0x42,
    REG_GYRO_RANGE = 0x43,
    REG_SOFT_RESET = 0x4a, /* SOFT_RST; imu_configure() uses it for something else */
    REG_POWER = 0x7d,
    REG_BANK = 0x7f,
    READ = 0x80,
};

/* In BANK_83. */
enum { REG_I2C_CONTROL = 0x6f };

/* Registers that the factory image sets up and whose meaning is not known.
 * The name carries the bank and the address. By the SC7U22, 06 and 08 may
 * route its interrupts, and clearing the low two bits of 30 may turn on the
 * pull-ups of CS and SDO. */
enum {
    REG_USER_06 = 0x06,
    REG_USER_08 = 0x08,
    REG_BANK8C_30 = 0x30,
};

enum { BANK_USER = 0, BANK_83 = 0x83, BANK_8C = 0x8c };
enum { SENSOR_ID = 0x6a };
enum { POWER_OFF = 0, POWER_ON = 6 };
enum { MOTION_READY = 0x03 }; /* The REG_STATUS bits a sample needs to be used. */

enum {
    AXES = 3,
    ACCEL_DIVIDER = 2, /* Raw counts per reported count. */
    GYRO_DIVIDER = 4,
    ACCEL_JUMP_LIMIT = 6000,
    GYRO_JUMP_LIMIT = 1200,
    RESYNC_SAMPLES = 4, /* Bound on consecutive ready outliers, including identical repeats. */
    HOLD_SAMPLES = 6,      /* Rejected samples that repeat the last reading. */
    GYRO_DECAY_STEP = 300, /* Per rejected sample after that. */
};

/* What one read from REG_STATUS on returns. */
typedef struct {
    uint8_t status;
    uint8_t accel[AXES][2], gyro[AXES][2]; /* 16 bits each, high byte first */
} MotionFrame;

_Static_assert(sizeof(MotionFrame) == 13, "motion sensor frame");

static inline void select_imu(void)
{
    GPIOC->ODR &= ~GPIO_Pin_13;
}

static inline void release_imu(void)
{
    GPIOC->ODR |= GPIO_Pin_13;
}

/* spi_exchange exchanges bytes in place. Keep the address and value
 * separate, as the sensor uses one chip-select window for both. */
static inline void write_reg(uint8_t reg, uint8_t value)
{
    select_imu();
    spi_exchange(&reg, 1);
    spi_exchange(&value, 1);
    release_imu();
}

static inline void read_reg(uint8_t reg, uint8_t *value)
{
    uint8_t command = reg | READ;
    select_imu();
    spi_read_register(&command, 1, value, 1);
    release_imu();
}

bool imu_identify(void)
{
    uint8_t id = 0;
    write_reg(REG_BANK, BANK_USER);
    delay_ms(10);
    read_reg(REG_ID, &id);
    return id == SENSOR_ID;
}

typedef struct {
    int16_t candidate[AXES];
    uint8_t count;
} JumpCheck;

/* The last reading that was reported, and how imu_read() is getting through
 * a run of samples it rejected. Only imu_read() changes it. */
static struct {
    int16_t accel[AXES];
    int16_t gyro[AXES];
    JumpCheck accel_jump, gyro_jump;
    bool valid; /* First ready sample has been accepted. */
    uint8_t missed; /* Rejected samples in a row, up to HOLD_SAMPLES. */
    bool decaying;  /* The hold has run out and the gyro is ramping to zero. */
    int16_t decay[AXES];
} last;

static inline int16_t sample(const uint8_t *p)
{
    return (int16_t)((p[0] << 8) | p[1]);
}

static inline void save_motion(const int16_t *accel, const int16_t *gyro)
{
    last.missed = 0;
    last.decaying = false;
    memcpy(last.accel, accel, sizeof last.accel);
    memcpy(last.gyro, gyro, sizeof last.gyro);
}

static inline int16_t toward_zero(int16_t value, int16_t step)
{
    if (value > 0)
        return (int16_t)(value - (value > step ? step : value));
    if (value < 0)
        return (int16_t)(value + (value < -step ? step : -value));
    return value;
}

/* After HOLD_SAMPLES missed samples the gyro ramps toward zero, while the
 * accelerometer continues to report the last accepted reading. */
static inline void hold_motion(int16_t *accel, int16_t *gyro)
{
    if (last.missed < HOLD_SAMPLES) {
        ++last.missed;
        memcpy(accel, last.accel, sizeof last.accel);
        memcpy(gyro, last.gyro, sizeof last.gyro);
        return;
    }
    if (!last.decaying) {
        last.decaying = true;
        memcpy(last.decay, last.gyro, sizeof last.gyro);
    }
    for (uint8_t i = 0; i < AXES; ++i)
        last.decay[i] = toward_zero(last.decay[i], GYRO_DECAY_STEP);
    memcpy(accel, last.accel, sizeof last.accel);
    memcpy(gyro, last.decay, sizeof last.gyro);
    memcpy(last.gyro, last.decay, sizeof last.gyro);
}

/* A completely high SPI burst is evidence of a failed read, not a
 * stationary IMU. Only inspect the whole burst on the exceptional status.
 * The other status bits and the full signed sensor ranges are retained. */
static bool frame_ready(const MotionFrame *frame)
{
    if ((frame->status & MOTION_READY) != MOTION_READY)
        return false;
    if (frame->status == UINT8_MAX) {
        const uint8_t *bytes = (const uint8_t *)frame;
        for (unsigned i = 1; i < sizeof *frame; ++i)
            if (bytes[i] != UINT8_MAX)
                return true;
        return false;
    }
    return true;
}

static bool near_motion(const int16_t a[AXES], const int16_t b[AXES], int limit)
{
    for (unsigned i = 0; i < AXES; ++i) {
        int delta = a[i] - b[i];
        if (delta > limit || delta < -limit)
            return false;
    }
    return true;
}

/* A large isolated change can be an SPI/data glitch. A normal sample is
 * never delayed; a sustained change confirms against the candidate, not
 * the stale baseline. Repeated identical data alone is not confirmation.
 * After RESYNC_SAMPLES ready outliers accept unconditionally, so even a
 * real abrupt change followed by identical samples cannot lock the filter.
 * Accelerometer and gyro have separate candidate states. */
static void filter_vector(int16_t value[AXES], const int16_t previous[AXES],
                          JumpCheck *jump, int limit)
{
    if (!last.valid || near_motion(value, previous, limit)) {
        jump->count = 0;
        return;
    }
    ++jump->count;
    if (jump->count >= RESYNC_SAMPLES ||
        (jump->count > 1 && near_motion(value, jump->candidate, limit) &&
         memcmp(value, jump->candidate, sizeof jump->candidate) != 0)) {
        jump->count = 0;
        return;
    }
    memcpy(jump->candidate, value, sizeof jump->candidate);
    memcpy(value, previous, sizeof jump->candidate);
}

static bool decode_motion(const MotionFrame *frame, int16_t *accel, int16_t *gyro)
{
    if (!frame_ready(frame))
        return false;

    for (uint8_t i = 0; i < AXES; ++i) {
        accel[i] = (int16_t)(sample(frame->accel[i]) / ACCEL_DIVIDER);
        gyro[i] = (int16_t)(sample(frame->gyro[i]) / GYRO_DIVIDER);
    }
    filter_vector(accel, last.accel, &last.accel_jump, ACCEL_JUMP_LIMIT);
    filter_vector(gyro, last.gyro, &last.gyro_jump, GYRO_JUMP_LIMIT);
    last.valid = true;
    return true;
}

RAM_CODE void imu_read(int16_t accel[3], int16_t gyro[3])
{
    uint8_t command = REG_STATUS | READ;
    MotionFrame frame;
    select_imu();
    spi_read_register(&command, 1, (uint8_t *)&frame, sizeof frame);
    release_imu();

    if (!decode_motion(&frame, accel, gyro))
        hold_motion(accel, gyro);
    else
        save_motion(accel, gyro);
}

bool imu_power_down(void)
{
    uint8_t power = 0xff;
    write_reg(REG_BANK, BANK_USER);
    delay_ms(20);
    write_reg(REG_POWER, POWER_OFF);
    delay_ms(200);
    read_reg(REG_POWER, &power);
    return power == POWER_OFF;
}

/* The register values are the factory image's. */
bool imu_configure(void)
{
    uint8_t value = 0;
    /* Switches the sensor's I2C interface off, which the SC7U22's driver does
     * when it is on SPI. This is not a reset: that is the value a5. */
    write_reg(REG_BANK, BANK_USER);
    delay_ms(1);
    write_reg(REG_SOFT_RESET, 0x66);
    delay_ms(1);
    write_reg(REG_BANK, BANK_83);
    delay_ms(1);
    write_reg(REG_I2C_CONTROL, 0x04);
    delay_ms(1);
    write_reg(REG_BANK, BANK_USER);
    delay_ms(1);
    write_reg(REG_SOFT_RESET, 0);
    delay_ms(1);

    if (!imu_identify() || !imu_power_down())
        return false;

    write_reg(REG_BANK, BANK_USER);
    delay_ms(1);
    write_reg(REG_POWER, POWER_ON);
    delay_ms(10);
    write_reg(REG_ACCEL_CONFIG, 0x8a);
    write_reg(REG_ACCEL_RANGE, 1);
    write_reg(REG_GYRO_CONFIG, 0xca);
    write_reg(REG_GYRO_RANGE, 2);
    write_reg(REG_COM_CONFIG, 0x50);
    write_reg(REG_USER_08, 0x05);

    read_reg(REG_USER_06, &value);
    value &= ~0x20;
    write_reg(REG_USER_06, value);
    read_reg(REG_COM_CONFIG, &value);
    value |= 0x10;
    write_reg(REG_COM_CONFIG, value);

    write_reg(REG_BANK, BANK_8C);
    delay_ms(1);
    read_reg(REG_BANK8C_30, &value);
    value &= ~3;
    write_reg(REG_BANK8C_30, value);
    write_reg(REG_BANK, BANK_USER);
    delay_ms(1);
    return true;
}
