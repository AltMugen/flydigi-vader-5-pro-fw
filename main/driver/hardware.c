#include "board.h"
#include "delay.h"
#include "driver/clock_setup.h"
#include "driver/mh2113_unlock.h"
#include "pins.h"
#include <misc.h>
#include <stm32f10x_iwdg.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

enum {
    /* The 40 kHz LSI divided by 64 counts 625 times a second. */
    WATCHDOG_RELOAD = 625,
};

/* 96-bit unique device ID. */
#define DEVICE_UID ((const volatile uint32_t *)0x1ffff7e8)

void hardware_init(void)
{
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_3);
    configure_clocks();
    serial_init();
    board_usb_init();
    board_pins_init();
    delay_init();
    storage_init();
    board_pwm_init();
    board_spi_init();
    wake_pin_init();
    board_adc_init();
    aux_clock(ENABLE);
    aux_disable();
}

void read_uid(uint32_t uid[3])
{
    const volatile uint32_t *id = DEVICE_UID;
    uid[0] = id[0];
    uid[1] = id[1];
    uid[2] = id[2];
}

ResetReason reset_reason(void)
{
    if (PWR_GetFlagStatus(PWR_FLAG_WU) == SET) {
        PWR_ClearFlag(PWR_FLAG_WU);
        return RESET_WAKE;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_PINRST) == SET) {
        RCC_ClearFlag();
        return RESET_PIN;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_PORRST) == SET) {
        RCC_ClearFlag();
        return RESET_POWER;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) == SET) {
        RCC_ClearFlag();
        return RESET_SOFTWARE;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) == SET) {
        RCC_ClearFlag();
        return RESET_IWDG;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) == SET) {
        RCC_ClearFlag();
        return RESET_WWDG;
    }
    return RESET_UNKNOWN;
}

void board_reset(void)
{
    __DSB();
    NVIC_SystemReset();
}

void watchdog_init(void)
{
    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
    IWDG_SetPrescaler(IWDG_Prescaler_64);
    IWDG_SetReload(WATCHDOG_RELOAD);
    IWDG_ReloadCounter();
    IWDG_Enable();
}

void watchdog_feed(void)
{
    IWDG_ReloadCounter();
}
