/* Native source-only adaptation of incoming Main report decoding and
 * the SI's three-sample IMU history / Switch report serialization.
 * Input is an existing RAM report only; no physical sensor or USB I/O.
 */
#include <stdint.h>
extern uint8_t stock_game[];

enum {
    MAIN_RAW = 0x3b0, BATTERY = 0, LX = 1, LY = 2, RX = 3, RY = 4,
    GYRO_X = 10, GYRO_Y = 12, GYRO_Z = 14,
    ACCEL_X = 16, ACCEL_Y = 18, ACCEL_Z = 20, LT = 22, RT = 23,
    SCRATCH = 0x8c, SCRATCH_AX = 0, SCRATCH_AZ = 2, SCRATCH_GX = 4,
    SCRATCH_AY = 6, SCRATCH_GY = 8,
    HISTORY = 0x242, HISTORY_AXIS_BYTES = 6,
    SAMPLE_COUNT = 3, AXIS_COUNT = 6, SWITCH_IMU_OFFSET = 23
};
static inline uint8_t main_byte(unsigned off) {
    return *(volatile uint8_t *)(stock_game + MAIN_RAW + off);
}
static inline uint16_t main_word(unsigned off) {
    return *(volatile uint16_t *)(stock_game + MAIN_RAW + off);
}
static inline int32_t signed_word(uint16_t word) {
    return (int16_t)word;
}
static inline int32_t inverted_word(uint16_t word) {
    /* Negation explicitly wraps the 16-bit minimum to itself. */
    return signed_word((uint16_t)(0u - word));
}

unsigned companion_battery(void) { return main_byte(BATTERY) & 15u; }
unsigned companion_lx(void) { unsigned v = main_byte(LX); return v | (v << 8); }
unsigned companion_ly(void) { unsigned v = main_byte(LY) ^ 255u; return v | (v << 8); }
unsigned companion_rx(void) { unsigned v = main_byte(RX); return v | (v << 8); }
unsigned companion_ry(void) { unsigned v = main_byte(RY) ^ 255u; return v | (v << 8); }
int32_t companion_gyro_x(void) { return signed_word(main_word(GYRO_X)); }
int32_t companion_gyro_y(void) { return inverted_word(main_word(GYRO_Y)); }
int32_t companion_gyro_z(void) { return signed_word(main_word(GYRO_Z)); }
int32_t companion_accel_x(void) { return signed_word(main_word(ACCEL_X)); }
int32_t companion_accel_y(void) { return inverted_word(main_word(ACCEL_Y)); }
int32_t companion_accel_z(void) { return signed_word(main_word(ACCEL_Z)); }
unsigned companion_lt(void) { return main_byte(LT); }
unsigned companion_rt(void) { return main_byte(RT); }

int32_t companion_imu_push(void) {
    volatile uint16_t *scratch = (volatile uint16_t *)(stock_game + SCRATCH);
    scratch[SCRATCH_AX/2] = (uint16_t)companion_accel_x();
    scratch[SCRATCH_AY/2] = (uint16_t)companion_accel_y();
    scratch[SCRATCH_AZ/2] = (uint16_t)companion_accel_z();
    scratch[SCRATCH_GX/2] = (uint16_t)companion_gyro_x();
    scratch[SCRATCH_GY/2] = (uint16_t)companion_gyro_y();
    int32_t gyro_z = companion_gyro_z();

    volatile uint16_t *history = (volatile uint16_t *)(stock_game + HISTORY);
    /* Shift sample-major across the stored axis-major lanes. */
    for (unsigned sample = 0; sample < SAMPLE_COUNT - 1; ++sample)
        for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
            history[axis * SAMPLE_COUNT + sample] =
                history[axis * SAMPLE_COUNT + sample + 1];

    history[0*SAMPLE_COUNT + 2] = scratch[SCRATCH_AX/2];
    history[1*SAMPLE_COUNT + 2] = scratch[SCRATCH_AY/2];
    history[2*SAMPLE_COUNT + 2] = scratch[SCRATCH_AZ/2];
    history[3*SAMPLE_COUNT + 2] = scratch[SCRATCH_GX/2];
    history[4*SAMPLE_COUNT + 2] = scratch[SCRATCH_GY/2];
    history[5*SAMPLE_COUNT + 2] = (uint16_t)gyro_z;
    return gyro_z;
}

void companion_switch_imu_pack(uint8_t *report) {
    const uint16_t *history = (const uint16_t *)(stock_game + HISTORY);
    uint8_t *out = report + SWITCH_IMU_OFFSET;
    for (unsigned sample = 0; sample < SAMPLE_COUNT; ++sample) {
        for (unsigned axis = 0; axis < AXIS_COUNT; ++axis) {
            uint16_t value = history[axis * SAMPLE_COUNT + sample];
            unsigned offset = (sample * AXIS_COUNT + axis) * 2;
            out[offset] = (uint8_t)value;
            out[offset + 1] = (uint8_t)(value >> 8);
        }
    }
}
