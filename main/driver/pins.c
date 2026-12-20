#include "driver/pins.h"
#include "driver/delay.h"
#include "driver/board_pins.h"
#include <stm32f10x_gpio.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

static inline void configure(GPIO_TypeDef *port, uint16_t pin, GPIOMode_TypeDef mode)
{
    GPIO_InitTypeDef config = {pin, GPIO_Speed_50MHz, mode};
    GPIO_Init(port, &config);
}

void pins_init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                               RCC_APB2Periph_GPIOC,
                           ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_Disable, ENABLE);
    configure(PIN_BOARD_POWER, GPIO_Mode_Out_PP);
    configure(PIN_STANDBY_2, GPIO_Mode_Out_PP);
    configure(PIN_STANDBY_0, GPIO_Mode_Out_PP);
    configure(PIN_STANDBY_1, GPIO_Mode_Out_PP);
    configure(PIN_WAKE, GPIO_Mode_IPD);
    configure(PIN_POWER_MODE_0, GPIO_Mode_Out_PP);
    configure(PIN_POWER_MODE_1, GPIO_Mode_Out_PP);
    configure(PIN_USB_ROUTE, GPIO_Mode_Out_PP);
    configure(PIN_MODE_SWITCH_1, GPIO_Mode_IPU);
    configure(PIN_MODE_SWITCH_2, GPIO_Mode_IPU);
    configure(PIN_MODE_SWITCH_3, GPIO_Mode_IPU);

    GPIO_WriteBit(PIN_BOARD_POWER, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_2, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_1, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_0, Bit_RESET);
    GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
    GPIO_WriteBit(PIN_POWER_MODE_1, Bit_RESET);
    GPIO_WriteBit(PIN_USB_ROUTE, Bit_SET);
}

void arm_wake_pin(void)
{
    PWR_WakeUpPinCmd(DISABLE);
    PWR_ClearFlag(PWR_FLAG_WU);
    PWR_ClearFlag(PWR_FLAG_SB);

    uint8_t low = 0;
    uint16_t timeout = 100;
    while (timeout--) {
        if (!GPIO_ReadInputDataBit(PIN_WAKE)) {
            if (++low == 8)
                break;
        } else {
            low = 0;
        }
        delay_ms(1);
    }
    PWR_WakeUpPinCmd(ENABLE);
}

void pins_active(void)
{
    GPIO_WriteBit(PIN_BOARD_POWER, Bit_RESET);
    delay_ms(200);
    GPIO_WriteBit(PIN_POWER_MODE_0, Bit_RESET);
    GPIO_WriteBit(PIN_POWER_MODE_1, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_0, Bit_RESET);
    GPIO_WriteBit(PIN_STANDBY_1, Bit_RESET);
    GPIO_WriteBit(PIN_STANDBY_2, Bit_RESET);
    /* These two are inputs with a pull-up. On this family the output latch
     * of such a pin selects the direction of the pull, so clearing it turns
     * the pull-up into a pull-down. The factory image does this, and why is
     * not known. PIN_MODE_SWITCH_3 keeps its pull-up. */
    GPIO_WriteBit(PIN_MODE_SWITCH_2, Bit_RESET);
    GPIO_WriteBit(PIN_MODE_SWITCH_1, Bit_RESET);
}

/* Sleep and idle leave the pins in the same state. */
static void raise_standby_pins(void)
{
    GPIO_WriteBit(PIN_STANDBY_0, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_1, Bit_SET);
    GPIO_WriteBit(PIN_STANDBY_2, Bit_SET);
}

void pins_sleep(void)
{
    raise_standby_pins();
}

void pins_idle(void)
{
    raise_standby_pins();
}

void wake_pin_init(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    PWR_WakeUpPinCmd(DISABLE);
}

void enter_standby(void)
{
    pins_active();
    arm_wake_pin();
    PWR_EnterSTANDBYMode();
}

void set_pin_mode(PinState mode)
{
    void (*modes[PIN_STATE_COUNT])(void) = {
        [PIN_STATE_SLEEP] = pins_sleep,
        [PIN_STATE_IDLE] = pins_idle,
        [PIN_STATE_ACTIVE] = pins_active,
    };
    if (mode < PIN_STATE_COUNT)
        modes[mode]();
}
