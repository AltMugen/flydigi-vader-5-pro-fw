#ifndef F5_TX_H
#define F5_TX_H
#include "driver.h"
#include "state.h"

#define RF_START_TICK   REG_ADDR32(0xf18)
#define RF_WAIT_TICKS   REG_ADDR32(0xf28)

inline void start_rx(u32 now, u32 wait)
{
    write_reg8(0xf00, 0x80);
    RF_WAIT_TICKS = wait - 1;
    RF_START_TICK = now;
    reg_rf_ll_ctrl_3 |= FLD_RF_CMD_SCHEDULE_EN;
    REG_ADDR16(0xf00) = 0x3f86;
}

static inline void reset_packet_counts(const u8 *cmd, ControllerCountState state)
{
    if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
        app_config.packet_counts = state;
        packet_counter[PACKETS_SENT] = 0;
        packet_counter[PACKETS_RECEIVED] = 0;
        sample_start = clock_time();
    }
}

#endif
