/* Shared receiver state and packet counters. */
#include "receiver.h"
#include "scheduler.h"

u16 report_count = 0;
u8 response_sync_seen = 0;
u16 fast_slot_count = 0;
u32 pairing_started = 0;
u16 rx_frame_irqs = 0;
volatile u32 receiver_id = 0;
u8 recent_pair_rssi = 0;
u32 active_tx_total = 0;
u8 ota_failure = 0, link_established = 0, update_enabled = 0;
PacketStats tx_rx_counts = {.tx = 0};
u16 io_counter_12 = 0, usb_rx_length = 0;

/* Vendor transfers and link timing. */
FirstBlock update_first_block = {{0}};
u8 link_tick_ready = 0;
u16 rx_valid_total = 0;
u32 stats_start_tick = 0, vendor_send_time = 0;

u8 hid_info[4];
