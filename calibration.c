/* Apply OTP and flash calibration, with the B80 CRC helper. */
#include "driver.h"
#include "app.h"
#include "storage.h"

extern u8 otp_program_flag;

int load_rf_cap(u32 addr)
{
    u8 cap = 255;
    flash_read_page(addr, 1, &cap);
    if (cap == 255)
        return 0;
    rf_update_internal_cap(cap);
    return 1;
}

int load_adc_trim(u32 addr)
{
    u8 flash[4] = {0};
    u32 otp_word = 0;
    if (!otp_program_flag)
        otp_set_active_mode();
    otp_read(0x3fd0, 1, &otp_word);
    if (!otp_program_flag)
        otp_set_deep_standby_mode();
    const u8 *otp = (const u8 *)&otp_word;
    if (addr == 0) {
        if (otp[1] != 255)
            adc_set_gpio_calib_vref(1000 + otp[0], otp[1] - 20);
        if (otp[3] != 255)
            adc_set_vbat_calib_vref(1000 + otp[2], otp[3] - 20);
    } else {
        flash_read_page(addr, 4, flash);
        {
            u16 vref;
            u8 offset;
            if (flash[1] != 255) {
                vref = 1000 + flash[0];
                offset = flash[1] - 20;
            } else if (otp[1] != 255) {
                vref = 1000 + otp[0];
                offset = otp[1] - 20;
            } else
                goto next_gpio;
            adc_set_gpio_calib_vref(vref, offset);
        }
    next_gpio:
        {
            u16 vref;
            u8 offset;
            if (flash[3] != 255) {
                vref = 1000 + flash[2];
                offset = flash[3] - 20;
            } else if (otp[3] != 255) {
                vref = 1000 + otp[2];
                offset = otp[3] - 20;
            } else
                return 1;
            adc_set_vbat_calib_vref(vref, offset);
        }
    }
    return 1;
}

void load_calibration(void)
{
    u32 mid;
    u8 uid[16];
    if ((u8)flash_read_mid_uid_with_check(&mid, uid) == 1) {
        switch (((u8 *)&mid)[2]) {
            case 0x10:
                load_adc_trim(0x00e0c7);
                load_rf_cap(0x00e000);
                break;
            case 0x11:
                load_adc_trim(0x01e0c7);
                load_rf_cap(0x01e000);
                break;
            case 0x13:
                load_adc_trim(0x0770c7);
                load_rf_cap(0x07e000);
                break;
            case 0x14:
                load_adc_trim(0x0fe0c7);
                load_rf_cap(0x0fe000);
                break;
            case 0x15:
                load_adc_trim(0x1fe0c7);
                load_rf_cap(0x1fe000);
                break;
            case 0x16:
                load_adc_trim(0x3fe0c7);
                load_rf_cap(0x3fe000);
                break;
            default:
                load_adc_trim(0);
        }
    } else
        load_adc_trim(0);
}

u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n)
{
    for (int j = 0; j < n; ++j)
        state = (state >> 4) ^ lookup[(state ^ p[j]) & 15];
    return state;
}
