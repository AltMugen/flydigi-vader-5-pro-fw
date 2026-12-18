#include "pins.h"
#include "delay.h"
#include <stm32f10x_gpio.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

static volatile uint8_t status;

uint8_t pin_status(void)
{
    return status;
}

static inline void configure(GPIO_TypeDef *port, uint16_t pin, GPIOMode_TypeDef mode)
{
    GPIO_InitTypeDef config = {pin, GPIO_Speed_50MHz, mode};
    GPIO_Init(port, &config);
}

void pins_init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOA |
                           RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC, ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_Disable, ENABLE);
    configure(GPIOB, GPIO_Pin_12, GPIO_Mode_Out_PP);
    configure(GPIOA, GPIO_Pin_13, GPIO_Mode_Out_PP);
    configure(GPIOC, GPIO_Pin_15, GPIO_Mode_Out_PP);
    configure(GPIOB, GPIO_Pin_2, GPIO_Mode_Out_PP);
    configure(GPIOA, GPIO_Pin_0, GPIO_Mode_IPD);
    configure(GPIOC, GPIO_Pin_14, GPIO_Mode_Out_PP);
    configure(GPIOA, GPIO_Pin_14, GPIO_Mode_Out_PP);
    configure(GPIOB, GPIO_Pin_7, GPIO_Mode_Out_PP);
    configure(GPIOB, GPIO_Pin_14, GPIO_Mode_IPU);
    configure(GPIOB, GPIO_Pin_13, GPIO_Mode_IPU);
    configure(GPIOA, GPIO_Pin_10, GPIO_Mode_IPU);

    status = 0;
    GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_SET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_13, Bit_SET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_SET);
    GPIO_WriteBit(GPIOC, GPIO_Pin_15, Bit_RESET);
    GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_7, Bit_SET);
}

void arm_wake_pin(void)
{
    PWR_WakeUpPinCmd(DISABLE);
    PWR_ClearFlag(PWR_FLAG_WU);
    PWR_ClearFlag(PWR_FLAG_SB);

    uint8_t low = 0;
    uint16_t timeout = 100;
    while (timeout--) {
        if (!GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0)) {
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
    GPIO_WriteBit(GPIOB, GPIO_Pin_12, Bit_RESET);
    delay_ms(200);
    GPIO_WriteBit(GPIOC, GPIO_Pin_14, Bit_RESET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_14, Bit_SET);
    GPIO_WriteBit(GPIOC, GPIO_Pin_15, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_RESET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_13, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_13, Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_14, Bit_RESET);
}

void pins_sleep(void)
{
    GPIO_WriteBit(GPIOC, GPIO_Pin_15, Bit_SET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_SET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_13, Bit_SET);
}

void pins_idle(void)
{
    GPIO_WriteBit(GPIOC, GPIO_Pin_15, Bit_SET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_2, Bit_SET);
    GPIO_WriteBit(GPIOA, GPIO_Pin_13, Bit_SET);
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
