#include "driver/hardware.h"
#include "driver/adc.h"
#include "driver/board.h"
#include "driver/delay.h"
#include "driver/clock_setup.h"
#include "driver/mh2113_unlock.h"
#include "driver/spi.h"
#include "driver/pins.h"
#include <misc.h>
#include <stm32f10x_iwdg.h>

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
    pins_init();
    delay_init();
    storage_init();
    board_pwm_init();
    spi_init();
    wake_pin_init();
    adc_configure();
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
