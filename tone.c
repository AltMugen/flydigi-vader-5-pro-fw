/* F5 single-carrier test. The channel and power controls match B80 EMI,
 * but the F5 leaves the current modulation and radio initialization alone. */
#include "driver.h"
#include "app.h"

void tone_set_power(u8 level)
{
    if (level & BIT(7))
        REG_ADDR8(0x1225) |= BIT(6);
    else
        REG_ADDR8(0x1225) &= ~BIT(6);

    reg_rf_ll_ctrl_0 = 0x55;
    sleep_us(150);
    sub_wr(0x1378, 1, 6, 6);
    sub_wr(0x137c, level & 0x3f, 6, 1);
}

static inline u8 frequency_trim(u16 mhz)
{
    if (mhz >= 2550)
        return 0;
    if (mhz >= 2520)
        return 1;
    if (mhz >= 2495)
        return 2;
    if (mhz >= 2465)
        return 3;
    if (mhz >= 2435)
        return 4;
    if (mhz >= 2405)
        return 5;
    if (mhz >= 2380)
        return 6;
    return 7;
}

void tone_set_channel(s8 channel)
{
    u16 mhz = 2400 + channel;
    u8 trim = frequency_trim(mhz);
    u16 freq = 2 * mhz + 1;
    REG_ADDR8(0x1244) = (freq << 1) | 1;
    REG_ADDR8(0x1245) = (REG_ADDR8(0x1245) & 0xc0) | ((freq >> 7) & 0x3f);
    REG_ADDR8(0x1229) = (REG_ADDR8(0x1229) & 0xc3) | (trim << 2);
}

void single_tone(u8 level, s8 channel)
{
    tone_set_channel(channel);
    reg_rf_ll_ctrl_0 = 0x45;
    tone_set_power(level);
}
