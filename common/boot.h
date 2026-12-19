#ifndef F5_BOOT_H
#define F5_BOOT_H
#include "driver.h"
#include "platform.h"
#include "calibration.h"

#if PACKAGE_TYPE != FLASH_PACKAGE
#error "Select FLASH_PACKAGE in the B80 SDK calibration.h for the Vader 5 Pro"
#endif

enum { WATCHDOG_MS = 800 };

static inline void init_platform(void)
{
    blc_pm_select_internal_32k_crystal();
    cpu_wakeup_init(INTERNAL_CAP_XTAL24M);
    wd_32k_stop();
    user_read_flash_value_calib();
    clock_init(SYS_CLK_48M_Crystal);
    gpio_init(1);
}

#endif
