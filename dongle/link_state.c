/* Link statistics and timing. */
#include "receiver.h"

TxPhase phase = TX_WAIT_REPLY;
u16 timer_period = 1000;
u8 link_tick_ready = 0;

u16 rx_valid_total = 0;
u32 stats_start_tick = 0, vendor_send_time = 0;
