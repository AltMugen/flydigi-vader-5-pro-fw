/* Shared radio link, update and power state. */
#include "state.h"

u8 reserved_after_link_tick[32];
u8 pair_flag;
u32 image_slot;
u32 paired_receiver_id;
u32 session_tick;

u32 flash_peer_offset = 0;
u8 peer_id_valid = 0;
u8 pair_save_pending = 0;
u8 peer_synced = 0;
u16 connect_timer = 0;
u16 active_ticks = 0;
u8 remote_seq_advanced = 0;
u8 tx_packet_flag = 0;
u8 rf_active_frame_type = 0;

u16 rolling_misses[CHANNEL_COUNT] = {0};
u16 current_misses[CHANNEL_COUNT] = {0};
u32 channel_stats_tick = 0;
u8 scan_round_count = 0;
u8 hop_holdoff = 0;
volatile u16 rx_window_timeouts = 0;
u16 rx_bad_checksums = 0;
int power_ctrl_state = 0;

DesktopPath previous_path = PATH_UNSET;
ConnectionStatus last_connection_status = STATUS_UNSET;
u8 link_status_reports = 0;
u8 short_command_packets[8][8] = {{0}};

VendorFrame usb_ep0_rx_buffer = {{0}};
u16 vendor_offset = 0;
u32 vendor_send_time = 0;
u8 usb_ota_running = 0;
u8 ota_failure = 0;
u32 image_file_size = 0;
u16 update_transfer_index = 0;
u32 ota_offset = 0;

/* One-second statistics, in reset order. */
u16 stats_slot_06 = 0;
u16 event_count_08 = 0;
u16 unknown_interval_value_11 = 0;
u16 unknown_interval_value_12 = 0;
u16 unknown_interval_value_13 = 0;
