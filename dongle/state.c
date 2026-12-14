#include "receiver.h"
#include "scheduler.h"

/* The SDK startup clears the entire state group. */
#define RX_BSS _attribute_session_(".bss.receiver")

u16 startup_delay = STARTUP_TICKS;
u32 pairing_access_code = DEFAULT_PAIR_ID;

RX_BSS u16 report_count = 0;
RX_BSS u8 reply_sync_seen = 0;
RX_BSS u16 fast_ticks = 0;
RX_BSS u32 pair_start = 0;
RX_BSS u16 rx_count = 0;
RX_BSS volatile u32 access_id = 0;
RX_BSS u8 last_rssi = 0;
RX_BSS u32 active_tx = 0;
RX_BSS u8 ota_failure = 0, connected = 0, update_enabled = 0;
RX_BSS PacketStats packet_stats = {.tx = 0};
RX_BSS u16 interval_io_slot_12 = 0, usb_rx_length = 0;
RX_BSS FirstBlock update_first_block = {{0}};
RX_BSS u8 timed_out = 0;
RX_BSS u16 rx_frames = 0;
RX_BSS u32 stats_time = 0, vendor_send_time = 0;
RX_BSS int (*pair_callback)(const PairPacket *) = 0;
RX_BSS u16 sent_count = 0;
RX_BSS u8 alternate = 0, rssi = 0;
RX_BSS u16 slow_ticks = 0, ota_word = 0;
RX_BSS u32 ota_offset = 0;
RX_BSS u16 links = 0;

u8 usb_tx_pool[4][80] = {{0}};
u32 pairing_time = 0;
u8 last_request = 0;

u8 hid_info[4];
