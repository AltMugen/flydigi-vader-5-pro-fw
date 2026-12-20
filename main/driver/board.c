#include "board.h"
#include "adc.h"
#include "pins.h"
#include "pwm.h"
#include "board_pins.h"
#include <easyflash.h>
#include <stm32f10x_gpio.h>

void board_adc_init(void)
{
    adc_configure();
}

void adc_start(void)
{
    adc_begin();
}

void read_axes(RawAxes *axes)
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

void storage_init(void)
{
    easyflash_init();
}

void read_buttons(ButtonPins *pins)
{
    pins->level[0] = GPIO_ReadInputDataBit(PIN_WAKE);
    pins->level[1] = 0;
    pins->level[2] = 0;
    pins->level[3] = 1;
}

uint8_t read_mode_switch(void)
{
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_1))
        return 1;
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_2))
        return 2;
    if (!GPIO_ReadInputDataBit(PIN_MODE_SWITCH_3))
        return 3;
    return 0;
}

void board_pins_init(void)
{
    pins_init();
}

void board_wake(void)
{
    pwm_stop(2);
    pwm_stop(3);
}
