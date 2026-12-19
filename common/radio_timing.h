#ifndef F5_RADIO_TIMING_H
#define F5_RADIO_TIMING_H
#include "driver.h"
#include "platform.h"

enum { TX_SETTLE_US = 113, RX_SETTLE_US = 85, TX_FAST_SETTLE_US = 71, RX_FAST_SETTLE_US = 55 };

/* Radio registers the B80 header leaves unnamed. The SDK library and its
 * B87 header use the same addresses for the purposes given here. */
#define RF_ACCESS_BYTE REG_ADDR8(0x40c)
/* Both ends use a five-byte access code. */
enum { ACCESS_CODE_BYTES = 5 };
/* Bits 0-4 hold the preamble length, as rf_set_preamble_len writes them.
 * Bit 6 is set in both factory images. */
#define RF_PREAMBLE             REG_ADDR8(0x402)
#define PREAMBLE_CONFIG(length) (0x40 | (length))
/* Threshold for matching the access code. The SDK sets it per radio mode without naming it. */
#define RF_SYNC_THRESHOLD REG_ADDR8(0x420)
/* F5 adjusts only the low byte of each settle time (microseconds minus one). */
#define RF_TX_SETTLE_LO REG_ADDR8(0xf04)
#define RF_RX_SETTLE_LO REG_ADDR8(0xf0c)
/* Link-layer commands, as rf_start_stx and rf_start_srx issue them. */
#define RF_LL_COMMAND      REG_ADDR8(0xf00)
#define RF_LL_COMMAND_WIDE REG_ADDR16(0xf00)
enum { RF_SINGLE_TX = 0x85, RF_SINGLE_RX = 0x3f86 };
#define RF_START_TICK REG_ADDR32(0xf18)
#define RF_RX_WAIT_US REG_ADDR32(0xf28)
/* Bits 0 and 1 select the shortened settle sequences. Bits 2-5 hold the
 * front-end capacitor trim that the EMI driver calls FE_CTRIM. */
#define RF_FRONT_END REG_ADDR8(0x1229)
enum { RX_FAST_SETTLE = BIT(0), TX_FAST_SETTLE = BIT(1), FE_TRIM_MASK = 0x3c, FE_TRIM_SHIFT = 2 };

/* Access-code pipes. SDK 3.6 keeps its helpers for these for the B80B only.
 * Bits 0-5 of the first register enable receive pipes. */
#define RF_RX_PIPES REG_ADDR8(0x407)
#define RF_TX_PIPE  REG_ADDR8(0xf15)
enum { RX_PIPE_MASK = 0x3f, TX_PIPE_MASK = 7, TX_PIPE_FORCE = 0xf0 };

/* The SDK's BLE helper writes the first four bytes of the shared access
 * code register. F5 also writes the low ID byte in the fifth position. */
static inline void use_access_code(u32 id, u8 tag)
{
    rf_set_ble_access_code_value((id & ~0xffu) | tag);
    RF_ACCESS_BYTE = id;
}

/* SETTLE_RESTORE returns to the normal settle times on the next change. */
enum { SETTLE_NORMAL, SETTLE_RESTORE, SETTLE_FAST };
extern int power_ctrl_state;
extern volatile u32 tx_power_timer;

void radio_power(void);
void init_rx_fast_settle(void);
void init_tx_fast_settle(void);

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
    power_ctrl_state = SETTLE_NORMAL;
    tx_power_timer = clock_time() | 1;
    init_rx_fast_settle();
    RF_FRONT_END &= ~RX_FAST_SETTLE;
    init_tx_fast_settle();
    RF_FRONT_END &= ~TX_FAST_SETTLE;
}

void power_tick(void);
void power_change(void);

#endif
