#include "driver/power_pins.h"
#include "driver/board_pins.h"
#include <stm32f10x_gpio.h>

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
