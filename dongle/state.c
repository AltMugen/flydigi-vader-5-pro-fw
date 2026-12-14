#include "receiver.h"
#include "scheduler.h"
#include "radio.h"
#include "test_mode.h"

/* Keep the two groups in declaration order, including the explicit zeros.
 * The SDK startup copies .data and clears .bss. */
#define RX_DATA _attribute_session_(".data.receiver")
#define RX_BSS _attribute_session_(".bss.receiver")

RX_DATA DeviceInfo device_info = {.signature = 0x01020304};
RX_DATA u8 link_code = RF_SYNC;
RX_DATA u16 hold_ticks = 2000;
RX_DATA u8 hop_channels[CHANNEL_COUNT] = DEFAULT_HOPS;
RX_DATA u16 startup_delay _attribute_aligned_(4) = 60000;
RX_DATA u32 pair_id = DEFAULT_PAIR_ID;

RX_BSS u16 report_count = 0;
RX_BSS u8 saw_sync = 0;
RX_BSS u16 fast_ticks = 0;
RX_BSS u32 pair_start = 0;
RX_BSS u16 rx_count = 0;
RX_BSS volatile u32 access_id = 0;
RX_BSS u8 last_rssi = 0;
RX_BSS u32 active_tx = 0;
RX_BSS u8 ota_failure = 0, connected = 0, update_enabled = 0;
RX_BSS PacketStats packet_stats = {.tx = 0};
RX_BSS u16 errors = 0, usb_rx_length = 0;
RX_BSS FirstBlock update_first_block = {{0}};
RX_BSS u8 timed_out = 0;
RX_BSS u16 rx_frames = 0;
RX_BSS u32 stats_time = 0, vendor_send_time = 0;
RX_BSS int (*pair_callback)(const u8 *) = 0;
RX_BSS u16 sent_count = 0;
RX_BSS u8 alternate = 0, rssi = 0;
RX_BSS u16 slow_ticks = 0, ota_word = 0;
RX_BSS u32 ota_offset = 0;
RX_BSS u16 links = 0;

RX_BSS u8 usb_tx_pool[4][80] = {{0}};
RX_BSS u32 pairing_time = 0;
RX_BSS u8 last_request = 0;
RX_BSS volatile u8 last_channel = 0;
RX_BSS volatile u32 tx_power_timer = 0;
RX_BSS int power_ctrl_state = 0;
RX_BSS u16 ota_index = 0, timeouts = 0;
RX_BSS ToneTest emi = {.state = TONE_IDLE};
RX_BSS u8 usb_ota_running _attribute_aligned_(4) = 0;
RX_BSS u8 *volatile frame = 0;
RX_BSS volatile u8 channel_index = 0;
RX_BSS u16 tx_count = 0;
RX_BSS u32 peer = 0;
RX_BSS u16 rx_bad_checksums = 0, vendor_offset = 0;
RX_BSS u8 confirmations = 0;
RX_BSS u16 busy_count = 0;
RX_BSS u32 last_tick = 0;
RX_BSS u16 fast_frames = 0;
RX_BSS u8 link_phase = 0;
RX_BSS u16 normal_frames = 0;
RX_BSS u8 previous_usb = 0, received = 0;
RX_BSS volatile int idle_time = 0;
RX_BSS u32 smooth_rssi = 0, report_time = 0;
RX_BSS u8 saw_data = 0;
RX_BSS u32 image_file_size = 0;
RX_BSS VendorFrame ep0_report_buffer = {{0}};

RX_BSS u8 ef_pending = 0, repeat_length = 0, dirty_groups = 0;
RX_BSS volatile u8 sent_kind = 0;
RX_BSS u8 last_usb = 0, special_pending = 0, channel_samples = 0, raw_length = 0;
RX_BSS Desktop desktop_reported = {.mouse = 0};
RX_BSS u8 special[40] = {0};

u8 hid_info[4];
