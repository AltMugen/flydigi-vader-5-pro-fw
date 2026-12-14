/* B80 wakeup path in the F5 build, including the second accepted OTP value.
 * This is a reconstruction of the observed code, not an SDK source file. */
#include "platform.h"
#include "b80_registers.h"

extern u8 analog_read(u8);
extern void analog_write(u8, u8);
extern void rf_turn_off_internal_cap(void), otp_auto_pce_enable(void);
extern void crystal_manual_settle(void), pm_wait_xtal_ready(void), pm_wait_bbpll_done(void);
extern u32 pm_get_32k_tick(void), (*pm_tim_recover)(u32);
extern void cpu_wakeup_no_deepretn_back_init(void);
extern void otp_set_active_mode(void), otp_set_deep_standby_mode(void);
extern void otp_read(u32, u32, void *);
extern u8 otp_program_flag, g_chip_version, pmParam[];

FN(cpu_wakeup_init)
void cpu_wakeup_init(int mode)
{
    REG32(0x800060) = 0xff080000;
    REG16(0x800064) = 0xf7ff;
    REG8(0x800066) = 6;
    if (mode & 2)
        rf_turn_off_internal_cap();
    if (REG8(0x800602) & 16) {
        analog_write(5, analog_read(5) | 32);
        otp_program_flag = 1;
        otp_auto_pce_enable();
    }
    g_chip_version = REG8(0x80007d);
    analog_write(6, 200);
    crystal_manual_settle();
    analog_write(0x8c, 2);
    analog_write(0x82, 0x65);
    analog_write(0x34, 0x80);
    analog_write(11, analog_read(11) & 128);
    analog_write(0, analog_read(0) & 127);
    analog_write(2, 0x84);
    analog_write(1, 0x4d);
    analog_write(0x25, 0);
    analog_write(0x26, 0);
    analog_write(0x27, 0);
    analog_write(0x28, 0);
    analog_write(0x29, 0);
    REG32(0x800c40) = 0x04040404;
    REG32(0x800c44) = 0x04040404;
    REG16(0x800c48) = 0x0404;
    REG8(0x800c4a) = 4;
    pm_wait_xtal_ready();
    pm_wait_bbpll_done();
    if (analog_read(0x7e) & 1)
        pmParam[0] = 1;
    if (pmParam[0]) {
        pmParam[2] = analog_read(0x44);
        if ((analog_read(0x44) & 5) == 1)
            pmParam[1] = 1;
        u32 ticks = pm_get_32k_tick();
        SYSTEM_TICK = pm_tim_recover(ticks);
        SYSTEM_CTRL |= 10;
    } else {
        SYSTEM_CTRL |= 10;
        cpu_wakeup_no_deepretn_back_init();
    }
    u32 value = ~0u;
    if (otp_program_flag != 1)
        otp_set_active_mode();
    otp_read(0x3fb4, 1, &value);
    if (otp_program_flag != 1)
        otp_set_deep_standby_mode();
    if (value == 0x10000000)
        goto ok;
    if (value != ~0u) {
        REG8(0x80006f) = 32;
        for (;;) {
        }
    }
ok:
    SYSTEM_IRQ_MASK |= 4;
    DMA_ENABLE = 0;
    DMA_IRQ_MASK = 0;
    GPIO_WAKEUP_IRQ |= 6;
}
