#include "base/ram_code.h"
#include "base/sampling.h"
#include "driver/adc.h"
#include "driver/board_pins.h"
#include "driver/imu.h"
#include <stm32f10x_gpio.h>

RAM_CODE void read_axes(RawAxes *axes)
{
    uint16_t raw[ADC_SLOTS];
    adc_sums(raw);
    axes->lx = raw[1];
    axes->ly = raw[3];
    axes->rx = raw[2];
    axes->ry = raw[0];
    axes->lt = raw[5];
    axes->rt = raw[7];
}

uint16_t read_battery(void)
{
    return adc_read_battery();
}

void read_buttons(ButtonPins *pins)
{
    pins->level[0] = GPIO_ReadInputDataBit(PIN_WAKE);
    pins->level[1] = 0;
    pins->level[2] = 0;
    pins->level[3] = 1;
}

SwitchPosition read_mode_switch(void)
{
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_1))
        return SWITCH_AT_DONGLE;
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_2))
        return SWITCH_AT_BLUETOOTH;
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_3))
        return SWITCH_AT_NS;
    return SWITCH_UNREAD;
}

bool board_imu_init(void)
{
    return imu_configure();
}

bool board_imu_sample(int16_t accel[3], int16_t gyro[3])
{
    if (!accel || !gyro)
        return false;
    imu_read(accel, gyro);
    return true;
}
