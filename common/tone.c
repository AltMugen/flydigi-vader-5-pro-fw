/* F5 single-carrier test. The channel and power controls match B80 EMI,
 * but the F5 leaves the current modulation and radio initialization alone. */
#include "driver.h"
#include "radio_timing.h"
#include "test_mode.h"

/* Names from the comments in the SDK's B80 emi.c. */
#define RF_VANT            REG_ADDR8(0x1225)
#define RF_CHANNEL_FREQ_LO REG_ADDR8(0x1244)
#define RF_CHANNEL_FREQ_HI REG_ADDR8(0x1245)
enum {
    VANT_ENABLE = BIT(6),
    TX_PA_POWER_OVERRIDE = 0x1378,
    TX_PA_POWER = 0x137c,
    TONE_VANT_FLAG = BIT(7),
    TONE_POWER_MASK = 0x3f,
    CHANNEL_FREQ_DIRECT = 1,
    CHANNEL_FREQ_HI_MASK = 0x3f,
    BASE_MHZ = 2400
};

void tone_set_power(u8 level)
{
    if (level & TONE_VANT_FLAG)
        RF_VANT |= VANT_ENABLE;
    else
        RF_VANT &= ~VANT_ENABLE;

    rf_set_txmode();
    sleep_us(150);
    sub_wr(TX_PA_POWER_OVERRIDE, 1, 6, 6);
    sub_wr(TX_PA_POWER, level & TONE_POWER_MASK, 6, 1);
}

static u8 frequency_trim(u16 mhz)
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
    u16 mhz = BASE_MHZ + channel;
    u8 trim = frequency_trim(mhz);
    u16 freq = 2 * mhz + 1;
    RF_CHANNEL_FREQ_LO = (freq << 1) | CHANNEL_FREQ_DIRECT;
    RF_CHANNEL_FREQ_HI =
        (RF_CHANNEL_FREQ_HI & ~CHANNEL_FREQ_HI_MASK) | ((freq >> 7) & CHANNEL_FREQ_HI_MASK);
    RF_FRONT_END = (RF_FRONT_END & ~FE_TRIM_MASK) | (trim << FE_TRIM_SHIFT);
}

void single_tone(u8 level, s8 channel)
{
    tone_set_channel(channel);
    reg_rf_ll_ctrl_0 = RF_TRX_OFF;
    tone_set_power(level);
}
