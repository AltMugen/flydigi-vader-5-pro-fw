#ifndef F5_RADIO_H
#define F5_RADIO_H
#include "driver.h"
#include "state.h"

enum { TX_SETTLE_US = 113, RX_SETTLE_US = 85 };

/* F5 radio accesses without a matching name in the B80 1.5.0 register header. */
#define RF_ACCESS_BYTE REG_ADDR8(0x40c)
/* F5 adjusts only the low byte of each settle time (microseconds minus one). */
#define RF_TX_SETTLE_LO REG_ADDR8(0xf04)
#define RF_RX_SETTLE_LO REG_ADDR8(0xf0c)

/* The SDK's BLE helper writes the first four bytes of the shared access
 * code register. F5 also writes the low ID byte in the fifth position. */
static inline void use_access_code(u32 id, u8 tag)
{
    rf_set_ble_access_code_value((id & ~0xffu) | tag);
    RF_ACCESS_BYTE = id;
}

void configure_timing_b0(void);
void configure_timing_a4(void);

static inline void init_settle_times(void)
{
    REG_ADDR16(0xf06) = 0;
    RF_RX_SETTLE_LO = RX_SETTLE_US - 1;
    REG_ADDR16(0xf0e) = 0;
    RF_TX_SETTLE_LO = TX_SETTLE_US - 1;
    REG_ADDR8(0xf10) = 0;
}

static inline void init_radio_power(void)
{
    power_ctrl_state = 0;
    tx_power_timer = clock_time() | 1;
    configure_timing_b0();
    REG_ADDR8(0x1229) &= ~BIT(0);
    configure_timing_a4();
    REG_ADDR8(0x1229) &= ~BIT(1);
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
