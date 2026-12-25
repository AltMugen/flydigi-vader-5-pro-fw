#ifndef SI_INPUT_H
#define SI_INPUT_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { SI_MAIN_REPORT_SIZE = 24, SI_XINPUT_REPORT_SIZE = 20,
       SI_IMU_SAMPLES = 3, SI_IMU_AXES = 6, SI_SWITCH_IMU_SIZE = 36 };
typedef struct {
    uint16_t lx, ly, rx, ry;
    uint8_t battery, lt, rt;
    int16_t accel[3], gyro[3];
    uint8_t buttons[4], reserved;
} SiMainInput;
typedef struct { int16_t sample[SI_IMU_SAMPLES][SI_IMU_AXES]; } SiImuHistory;
typedef struct {
    uint32_t buttons;
    int8_t dpad;
    uint8_t lt, rt;
    uint16_t lx, ly, rx, ry;
} SiXInputState;
typedef struct { uint8_t previous[SI_XINPUT_REPORT_SIZE]; bool force; } SiXInputHistory;
void si_main_input_decode(SiMainInput *out, const uint8_t raw[SI_MAIN_REPORT_SIZE]);
void si_imu_push(SiImuHistory *history, const SiMainInput *input);
void si_switch_imu_pack(uint8_t out[SI_SWITCH_IMU_SIZE], const SiImuHistory *history);
int16_t si_mean_four(const int16_t values[4]);
void si_xinput_encode(uint8_t out[SI_XINPUT_REPORT_SIZE], const SiXInputState *state);
bool si_xinput_should_send(SiXInputHistory *history, const uint8_t report[SI_XINPUT_REPORT_SIZE]);
#endif
