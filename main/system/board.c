#include "board.h"
#include "driver/adc.h"
#include "driver/pins.h"
#include "driver/pwm.h"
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
    /* Keep the scan loop that GCC 12 otherwise folds into paired stores. */
#pragma GCC unroll 1
    for (unsigned i = 0; i < 4; ++i) {
        switch (i) {
        case 0:
            pins->level[i] = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0);
            break;
        case 1:
        case 2:
            pins->level[i] = 0;
            break;
        case 3:
            pins->level[i] = 1;
            break;
        default:
            return;
        }
    }
}

uint8_t read_mode_switch(void)
{
    if (!GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_14))
        return 1;
    if (!GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_13))
        return 2;
    if (!GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_10))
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
    case 0:
        GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
        GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_RESET);
        break;
    case 1:
    case 2:
        GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_SET);
        GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_SET);
        break;
    default:
        GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
        GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_SET);
        break;
    }
}

void set_board_power(uint8_t enabled)
{
    if (enabled)
        GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_SET);
    else
        GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_RESET);
}

void board_power_off(void)
{
    GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_RESET);
}

void set_usb_route(uint8_t enabled)
{
    if (enabled)
        GPIO_WriteBit(GPIOB, GPIO_Pin_7, Bit_SET);
    else
        GPIO_WriteBit(GPIOB, GPIO_Pin_7, Bit_RESET);
}

void pins_power_down(void)
{
    GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_7, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_SET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_SET);
}

void pins_standby(void)
{
    GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_7, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_SET);
}

int board_pin_status(void)
{
    return pin_status() == 1;
}

void board_wake(void)
{
    pwm_stop(2);
    pwm_stop(3);
}
