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

void set_power_mode(uint8_t mode)
{
    switch (mode) {
        case RADIO_POWER_LOW_LOW:
            GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
            GPIO_WriteBit(PIN_POWER_MODE_1, Bit_RESET);
            break;
        case RADIO_POWER_HIGH_HIGH:
        case RADIO_POWER_HIGH_HIGH_2:
            GPIO_WriteBit(PIN_POWER_MODE_0, Bit_SET);
            GPIO_WriteBit(PIN_POWER_MODE_1, Bit_SET);
            break;
        case RADIO_POWER_LOW_HIGH:
        default:
            GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
            GPIO_WriteBit(PIN_POWER_MODE_1, Bit_SET);
            break;
    }
}

void set_board_power(uint8_t enabled)
{
    if (enabled)
        GPIO_WriteBit(PIN_BOARD_POWER, Bit_SET);
    else
        GPIO_WriteBit(PIN_BOARD_POWER, Bit_RESET);
}

void board_power_off(void)
{
    GPIO_WriteBit(PIN_BOARD_POWER, Bit_RESET);
}

void set_usb_route(uint8_t enabled)
{
    if (enabled)
        GPIO_WriteBit(PIN_USB_ROUTE, Bit_SET);
    else
        GPIO_WriteBit(PIN_USB_ROUTE, Bit_RESET);
}

void pins_power_down(void)
{
    GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
    GPIO_WriteBit(PIN_POWER_MODE_1, Bit_RESET);
    GPIO_WriteBit(PIN_USB_ROUTE, Bit_RESET);
    GPIO_WriteBit(PIN_BOARD_POWER, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_1, Bit_SET);
}

void pins_standby(void)
{
    GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
    GPIO_WriteBit(PIN_POWER_MODE_1, Bit_RESET);
    GPIO_WriteBit(PIN_USB_ROUTE, Bit_RESET);
    GPIO_WriteBit(PIN_BOARD_POWER, Bit_RESET);
    GPIO_WriteBit(PIN_STANDBY_1, Bit_SET);
}

void board_wake(void)
{
    pwm_stop(2);
    pwm_stop(3);
}
