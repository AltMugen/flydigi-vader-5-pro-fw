/* B80 RX/TX settling and the two RF timing banks used by both products. */
#include "driver.h"
#include "app.h"
#include "radio.h"

_attribute_ram_code_sec_ void radio_power(void)
{
    if (power_ctrl_state > 1) {
        RF_TX_SETTLE_LO = 71 - 1;
        REG_ADDR8(0x1229) |= BIT(1);
        RF_RX_SETTLE_LO = 55 - 1;
        REG_ADDR8(0x1229) |= BIT(0);
    } else {
        RF_TX_SETTLE_LO = TX_SETTLE_US - 1;
        REG_ADDR8(0x1229) &= ~BIT(1);
        RF_RX_SETTLE_LO = RX_SETTLE_US - 1;
        REG_ADDR8(0x1229) &= ~BIT(0);
    }
}

static void timing_pair(u32 addr, u8 value)
{
    REG_ADDR8(addr) = value;
    REG_ADDR8(addr + 1) &= ~1;
}

void configure_timing_b0(void)
{
    REG_ADDR8(0x1284) = (REG_ADDR8(0x1284) & 0x87) | 0x30;
    timing_pair(0x12b0, 0);
    timing_pair(0x12b2, 16);
    timing_pair(0x12b4, 16);
    timing_pair(0x12b6, 50);
    timing_pair(0x12b8, 88);
    timing_pair(0x12ba, 88);
}

void configure_timing_a4(void)
{
    REG_ADDR8(0x1284) = (REG_ADDR8(0x1284) & 0xf8) | 2;
    timing_pair(0x12a4, 0);
    timing_pair(0x12a6, 16);
    timing_pair(0x12a8, 98);
    timing_pair(0x12aa, 100);
    timing_pair(0x12ac, 106);
    timing_pair(0x12ae, 106);
    timing_pair(0x12bc, 98);
}

_attribute_ram_code_sec_ void power_tick(void)
{
    u32 previous = tx_power_timer;
    if (reg_system_tick - previous > 2 * CLOCK_16M_SYS_TIMER_CLK_1S) {
        tx_power_timer = reg_system_tick;
        power_ctrl_state = 1;
    }
}

_attribute_ram_code_sec_ void power_change(void)
{
    if (power_ctrl_state == 1)
        power_ctrl_state = 0;
    else
        power_ctrl_state = 2;
}
