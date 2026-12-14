#ifndef F5_RADIO_H
#define F5_RADIO_H
#include "driver.h"
#include "state.h"

enum { TX_SETTLE_US = 113, RX_SETTLE_US = 85 };

/* F5 radio accesses without a matching name in the B80 1.5.0 register header. */
#define RF_ACCESS_CODE REG_ADDR32(0x408)
#define RF_ACCESS_BYTE REG_ADDR8(0x40c)
/* F5 adjusts only the low byte of each settle time (microseconds minus one). */
#define RF_TX_SETTLE_LO REG_ADDR8(0xf04)
#define RF_RX_SETTLE_LO REG_ADDR8(0xf0c)

/* The fifth access byte holds the low byte of the ID. */
static inline void use_access_code(u32 id, u8 tag)
{
    RF_ACCESS_CODE = (id & ~0xffu) | tag;
    RF_ACCESS_BYTE = id;
}

inline void power_tick(void)
{
    u32 previous = tx_power_timer;
    if (reg_system_tick - previous > 2 * CLOCK_16M_SYS_TIMER_CLK_1S) {
        tx_power_timer = reg_system_tick;
        power_ctrl_state = 1;
    }
}

inline void power_change(void)
{
    if (power_ctrl_state == 1)
        power_ctrl_state = 0;
    else
        power_ctrl_state = 2;
}

#endif
