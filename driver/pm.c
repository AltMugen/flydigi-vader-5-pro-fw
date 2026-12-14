/* Reconstructed B80 driver for the F5. The SDK 1.5.0 pm.o contains a
 * different cpu_wakeup_init in the same RAM section as the other routines. */
#include "lib/include/pm.h"
#include "analog.h"
#include "lib/include/otp/otp_base.h"
#include "lib/include/otp/otp_read.h"
#include "lib/include/rf_drv.h"

extern void start_suspend(void);
extern void sleep_us(unsigned long us);

enum { SYSTEM_TICKS_PER_US = 16 };

/* As in the B80 PM library, keep these register accesses in flash.
 * The SDK application headers inline both helpers into the RAM callers. */
static _attribute_no_inline_ unsigned long clock_time(void)
{
    return reg_system_tick;
}

static _attribute_no_inline_ unsigned char irq_disable(void)
{
    unsigned char enabled = reg_irq_en;
    reg_irq_en = 0;
    return enabled;
}

unsigned char otp_program_flag = 0;
unsigned char g_chip_version = 0;

cpu_pm_handler_t cpu_sleep_wakeup_and_longsleep;
pm_para_t pmParam;
pm_tim_recover_handler_t pm_tim_recover;
check_32k_clk_handler_t pm_check_32k_clk_stable = 0;
unsigned int g_pm_watchdog_enable = 0;

volatile pm_r_delay_cycle_s g_pm_r_delay_cycle = {15, 7};
volatile pm_early_wakeup_time_us_s g_pm_early_wakeup_time_us = {900, 590, 1090, 1100};

_attribute_data_retention_ unsigned int g_pm_suspend_delay_us = 200;
_attribute_data_retention_ unsigned int g_pm_xtal_stable_suspend_nopnum = 250;
_attribute_data_retention_ unsigned int g_pm_xtal_stable_loopnum = 10;
_attribute_data_retention_ static unsigned char g_pm_suspend_power_cfg = 0x83;
_attribute_data_retention_ suspend_handler_t func_before_suspend;
_attribute_data_retention_ misc_para_t blt_miscParam;
_attribute_data_retention_ unsigned char tl_24mrc_cal = 0x80;
_attribute_data_retention_ unsigned int RAM_CRC_EN_16KRAM_TIME = 40000000;
_attribute_data_retention_ unsigned int RAM_CRC_EN_32KRAM_TIME = 96000000;
_attribute_data_retention_ unsigned short tl_multi_addr;
_attribute_data_retention_ unsigned int tick_32k_calib;
_attribute_data_retention_ unsigned int tick_cur;
_attribute_data_retention_ unsigned int tick_32k_cur;
_attribute_data_retention_ unsigned char pm_long_suspend;

/* The SDK also exports these timing setters. They share the retention
 * variables above. This image links only pm_set_suspend_power_cfg. */
void pm_set_wakeup_time_param(pm_r_delay_cycle_s param)
{
    g_pm_r_delay_cycle.deep_r_delay_cycle = param.deep_r_delay_cycle;
    g_pm_r_delay_cycle.suspend_ret_r_delay_cycle = param.suspend_ret_r_delay_cycle;
    unsigned short deep = ((g_pm_r_delay_cycle.deep_r_delay_cycle + 1) * 125) >> 1;
    unsigned short suspend = ((g_pm_r_delay_cycle.suspend_ret_r_delay_cycle + 1) * 125) >> 1;
    g_pm_early_wakeup_time_us.suspend = suspend + 200 + g_pm_suspend_delay_us;
    g_pm_early_wakeup_time_us.deep_ret = suspend + 90;
    g_pm_early_wakeup_time_us.deep = deep + 90;
    if (g_pm_early_wakeup_time_us.deep < g_pm_early_wakeup_time_us.suspend)
        g_pm_early_wakeup_time_us.min = g_pm_early_wakeup_time_us.suspend + 200;
    else
        g_pm_early_wakeup_time_us.min = g_pm_early_wakeup_time_us.deep + 200;
}

void pm_set_xtal_stable_timer_param(unsigned int delay_us, unsigned int loopnum,
                                    unsigned int nopnum)
{
    g_pm_xtal_stable_suspend_nopnum = nopnum;
    g_pm_xtal_stable_loopnum = loopnum;
    g_pm_suspend_delay_us = delay_us;
    g_pm_early_wakeup_time_us.suspend =
        delay_us + 200 + (((g_pm_r_delay_cycle.suspend_ret_r_delay_cycle + 1) * 125) >> 1);
    if (g_pm_early_wakeup_time_us.deep < g_pm_early_wakeup_time_us.suspend)
        g_pm_early_wakeup_time_us.min = g_pm_early_wakeup_time_us.suspend + 200;
    else
        g_pm_early_wakeup_time_us.min = g_pm_early_wakeup_time_us.deep + 200;
}

void pm_set_suspend_power_cfg(pm_suspend_power_cfg_e value, unsigned char on_off)
{
    if (!on_off)
        g_pm_suspend_power_cfg |= value;
    else
        g_pm_suspend_power_cfg &= ~value;
}

void bls_pm_registerFuncBeforeSuspend(suspend_handler_t func)
{
    func_before_suspend = func;
}

_attribute_ram_code_sec_ void pm_wait_bbpll_done(void)
{
    unsigned char saved = analog_read(0x81);
    analog_write(0x81, saved | BIT(6));
    for (unsigned char i = 0; i < 3; ++i) {
        for (volatile unsigned char delay = 0; delay < 30; ++delay) {
            CLOCK_DLY_1_CYC;
        }
        if (analog_read(0x88) & BIT(5)) {
            analog_write(0x81, saved & ~BIT(6));
            break;
        }
        if (i == 0)
            analog_write(1, 0x4e);
        else if (i == 1)
            analog_write(1, 0x4b);
        else
            analog_write(0x81, saved & ~BIT(6));
    }
}

_attribute_ram_code_sec_ void crystal_manual_settle(void)
{
    unsigned char v = analog_read(0x40);
    analog_write(0x40, v | BIT(1));
    analog_write(0x40, v & ~BIT(1));
    v = analog_read(5);
    analog_write(5, v | BIT(3));
    analog_write(5, v & ~BIT(3));
}

_attribute_ram_code_sec_ void start_reboot(void)
{
    irq_disable();
    reg_pwdn_ctrl = FLD_PWDN_CTRL_REBOOT;
    while (1) {
    }
}

_attribute_ram_code_sec_ void pm_wait_xtal_ready(void)
{
    /* Both delay loops and the timer sample use volatile storage in the SDK. */
    volatile unsigned int j, i, t;
    reg_system_ctrl |= FLD_SYSTEM_TIMER_MANUAL_EN;
    for (i = 0; i < g_pm_xtal_stable_loopnum; ++i) {
        t = clock_time();
        for (j = 0; j < 50; ++j) {
            CLOCK_DLY_1_CYC;
        }
        if (clock_time() - t > 20 * SYSTEM_TICKS_PER_US)
            break;
    }
    if (i == g_pm_xtal_stable_loopnum) {
        analog_write(DEEP_ANA_REG0, analog_read(DEEP_ANA_REG0) | BIT(1));
        start_reboot();
    }
    reg_system_ctrl &= ~FLD_SYSTEM_TIMER_MANUAL_EN;
}

_attribute_ram_code_sec_ void sleep_start(void)
{
    analog_write(0x34, g_pm_suspend_power_cfg);
    analog_write(0xe4, 0x10);
    analog_write(0x82, 0x85);
    if (otp_program_flag)
        otp_set_deep_standby_mode();
    else
        reg_gpio_pe_ie = 0;
    start_suspend();
    crystal_manual_settle();
    if (otp_program_flag)
        otp_set_active_mode();
    else
        reg_gpio_pe_ie = 15;
    analog_write(0x82, 0x65);
    analog_write(0xe4, 0);
    analog_write(0x34, 0x80);
    volatile unsigned int i;
    if (otp_program_flag) {
        unsigned int delay = g_pm_xtal_stable_suspend_nopnum - 60;
        for (i = 0; i < delay; ++i) {
            CLOCK_DLY_1_CYC;
        }
    } else {
        for (i = 0; i < g_pm_xtal_stable_suspend_nopnum; ++i) {
            CLOCK_DLY_1_CYC;
        }
    }
    pm_wait_xtal_ready();
    pm_wait_bbpll_done();
}

_attribute_ram_code_sec_ unsigned int pm_get_32k_tick(void)
{
    /* The analog counter is read one byte at a time across clock domains. */
    unsigned int previous = 0;
    for (unsigned int i = 0;; ++i) {
        unsigned int tick = analog_read(0x43);
        tick = (tick << 8) + analog_read(0x42);
        tick = (tick << 8) + analog_read(0x41);
        tick = (tick << 8) + analog_read(0x40);
        if (i) {
            if (tick - previous <= 1)
                return tick;
            if ((tick ^ previous) == 1)
                return previous;
        }
        previous = tick;
    }
}

_attribute_ram_code_sec_ void cpu_set_32k_tick(unsigned int tick)
{
    reg_system_ctrl |= FLD_SYSTEM_32K_WR_EN;
    while (reg_system_status & FLD_SYSTEM_32K_TIMER_BUSY) {
    }
    reg_system_32k_tick_wt = tick;
    reg_system_status = FLD_SYSTEM_32K_TIMER_SYCN_TRIG;
    CLOCK_DLY_10_CYC;
    CLOCK_DLY_6_CYC;
    while (reg_system_status & FLD_SYSTEM_32K_TIMER_SYCN_TRIG) {
    }
}

static _attribute_no_inline_ void pwm_kick_32k_pad(unsigned int us)
{
    reg_clk_sel = (unsigned char)SYS_CLK_16M_Crystal;
    reg_pwm_clk = 0xf3;
    reg_gpio_func_mux(GPIO_PC2) = 3;
    reg_gpio_pc_gpio = 0xfb;
    reg_pwm_cycle(0) = (2 << 16) | 1;
    reg_pwm0_enable = 1;
    sleep_us(us);
    reg_clk_sel = 6;
    reg_pwm_clk = 0;
    reg_pwm_cycle(0) = 0;
    reg_gpio_pc_gpio = 0xff;
    reg_gpio_func_mux(GPIO_PC2) = 0;
    reg_pwm0_enable = 0;
}

static _attribute_no_inline_ int pwm_kick_32k_pad_times(unsigned int count)
{
    analog_write(0x2d, 0x95);
    analog_write(5, 0);
    for (int i = 0; (unsigned int)i < count; i++) {
        pwm_kick_32k_pad(10 * 1000);
        unsigned int start = pm_get_32k_tick();
        sleep_us(305);
        if (pm_get_32k_tick() != start)
            return 0;
    }
    return 1;
}

static _attribute_no_inline_ void cpu_wakeup_no_deepretn_back_init(void)
{
    if (blt_miscParam.pad32k_en)
        pwm_kick_32k_pad_times(10);
    else
        rc_32k_cal();
}

void cpu_set_gpio_wakeup(GPIO_PinTypeDef pin, GPIO_LevelTypeDef pol, int en)
{
    unsigned char mask = pin;
    unsigned char group = pin >> 8;
    unsigned char reg = group == (GPIO_GROUPF >> 8) ? 0x24 : 0x20 + group;
    unsigned char tmp = analog_read(reg);
    if (pol)
        tmp &= ~mask;
    else
        tmp |= mask;
    analog_write(reg, tmp);
    reg = group == (GPIO_GROUPF >> 8) ? 0x29 : 0x25 + group;
    tmp = analog_read(reg);
    if (en)
        tmp |= mask;
    else
        tmp &= ~mask;
    analog_write(reg, tmp);
}

_attribute_ram_code_sec_ void cpu_wakeup_init(XTAL_TypeDef mode)
{
    REG_ADDR32(0x60) = 0xff080000;
    REG_ADDR16(0x64) = 0xf7ff;
    reg_clk_sel = 6;
    if (mode & EXTERNAL_XTAL_EXTERNAL_CAP_24M)
        rf_turn_off_internal_cap();
    if (REG_ADDR8(0x602) & BIT(4)) {
        analog_write(5, analog_read(5) | BIT(5));
        otp_program_flag = 1;
        otp_auto_pce_enable();
    }
    g_chip_version = REG_ADDR8(0x7d);
    analog_write(6, 0xc8);
    crystal_manual_settle();
    analog_write(0x8c, 2);
    analog_write(0x82, 0x65);
    analog_write(0x34, 0x80);
    analog_write(0x0b, analog_read(0x0b) & BIT(7));
    analog_write(0, analog_read(0) & 0x7f);
    analog_write(2, 0x84);
    analog_write(1, 0x4d);
    analog_write(0x25, 0);
    analog_write(0x26, 0);
    analog_write(0x27, 0);
    analog_write(0x28, 0);
    analog_write(0x29, 0);
    REG_ADDR32(0xc40) = 0x04040404;
    REG_ADDR32(0xc44) = 0x04040404;
    REG_ADDR16(0xc48) = 0x0404;
    reg_dma9_addrhh = 4;
    pm_wait_xtal_ready();
    pm_wait_bbpll_done();
    if (analog_read(0x7e) & 1)
        pmParam.is_deepretn_back = 1;
    if (pmParam.is_deepretn_back) {
        pmParam.wakeup_src = analog_read(0x44);
        if ((analog_read(0x44) & (WAKEUP_STATUS_PAD | WAKEUP_STATUS_TIMER)) == WAKEUP_STATUS_PAD)
            pmParam.is_pad_wakeup = 1;
        unsigned int ticks = pm_get_32k_tick();
        reg_system_tick = pm_tim_recover(ticks);
        reg_system_ctrl |= FLD_SYSTEM_TIMER_MANUAL_EN | FLD_SYSTEM_32K_CAL_EN;
    } else {
        reg_system_ctrl |= FLD_SYSTEM_TIMER_MANUAL_EN | FLD_SYSTEM_32K_CAL_EN;
        cpu_wakeup_no_deepretn_back_init();
    }
    unsigned int value = ~0u;
    if (otp_program_flag != 1)
        otp_set_active_mode();
    otp_read(0x3fb4, 1, &value);
    if (otp_program_flag != 1)
        otp_set_deep_standby_mode();
    /* This F5 revision also accepts an erased OTP word. */
    if (value != 0x10000000) {
        if (value != ~0u) {
            reg_pwdn_ctrl = FLD_PWDN_CTRL_REBOOT;
            while (1) {
            }
        }
    }
    reg_system_irq_mask |= BIT(2);
    reg_dma_chn_en = 0;
    reg_dma_chn_irq_msk = 0;
    reg_gpio_wakeup_irq |= FLD_GPIO_CORE_WAKEUP_EN | FLD_GPIO_CORE_INTERRUPT_EN;
}
