/* Radio settle times and the shortened settle sequences used by both products.
 * The sequences follow the SDK's B87 rf_rx_fast_settle_init and
 * rf_tx_fast_settle_init. The B80 SDK has no such helpers. */
#include "driver.h"
#include "radio_timing.h"

int power_ctrl_state;
volatile u32 tx_power_timer;

_attribute_ram_code_sec_ void radio_power(void)
{
    if (power_ctrl_state > SETTLE_RESTORE) {
        RF_TX_SETTLE_LO = TX_FAST_SETTLE_US - 1;
        RF_FRONT_END |= TX_FAST_SETTLE;
        RF_RX_SETTLE_LO = RX_FAST_SETTLE_US - 1;
        RF_FRONT_END |= RX_FAST_SETTLE;
    } else {
        RF_TX_SETTLE_LO = TX_SETTLE_US - 1;
        RF_FRONT_END &= ~TX_FAST_SETTLE;
        RF_RX_SETTLE_LO = RX_SETTLE_US - 1;
        RF_FRONT_END &= ~RX_FAST_SETTLE;
    }
}

/* Each sequence is a row of 9-bit step times. This firmware keeps bit 8 clear.
 * The meaning of the single steps and of the mode fields is not documented. */
#define RF_SETTLE_MODE REG_ADDR8(0x1284)
enum {
    RX_SEQUENCE = 0x12b0,
    TX_SEQUENCE = 0x12a4,
    TX_SEQUENCE_LAST = 0x12bc,
    RX_MODE_MASK = 0x78,
    RX_MODE = 0x30,
    TX_MODE_MASK = 0x07,
    TX_MODE = 2
};

static void set_step(u32 addr, u8 value)
{
    REG_ADDR8(addr) = value;
    REG_ADDR8(addr + 1) &= ~1;
}

void init_rx_fast_settle(void)
{
    RF_SETTLE_MODE = (RF_SETTLE_MODE & ~RX_MODE_MASK) | RX_MODE;
    set_step(RX_SEQUENCE + 0, 0);
    set_step(RX_SEQUENCE + 2, 16);
    set_step(RX_SEQUENCE + 4, 16);
    set_step(RX_SEQUENCE + 6, 50);
    set_step(RX_SEQUENCE + 8, 88);
    set_step(RX_SEQUENCE + 10, 88);
}

void init_tx_fast_settle(void)
{
    RF_SETTLE_MODE = (RF_SETTLE_MODE & ~TX_MODE_MASK) | TX_MODE;
    set_step(TX_SEQUENCE + 0, 0);
    set_step(TX_SEQUENCE + 2, 16);
    set_step(TX_SEQUENCE + 4, 98);
    set_step(TX_SEQUENCE + 6, 100);
    set_step(TX_SEQUENCE + 8, 106);
    set_step(TX_SEQUENCE + 10, 106);
    set_step(TX_SEQUENCE_LAST, 98);
}

_attribute_ram_code_sec_ void power_tick(void)
{
    u32 previous = tx_power_timer;
    if (reg_system_tick - previous > 2 * CLOCK_16M_SYS_TIMER_CLK_1S) {
        tx_power_timer = reg_system_tick;
        power_ctrl_state = SETTLE_RESTORE;
    }
}

_attribute_ram_code_sec_ void power_change(void)
{
    if (power_ctrl_state == SETTLE_RESTORE)
        power_ctrl_state = SETTLE_NORMAL;
    else
        power_ctrl_state = SETTLE_FAST;
}
