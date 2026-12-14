/* Vendor transfer state and timers. */
#include "receiver.h"

FirstBlock update_first_block = {{0}};
u8 link_tick_ready = 0;
u16 rx_valid_total = 0;
u32 stats_start_tick = 0, vendor_send_time = 0;
