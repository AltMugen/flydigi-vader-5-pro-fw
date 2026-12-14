/* Receiver globals in declaration order. Explicit initializers distinguish
 * zero-initialized state from tentative definitions in the SDK. */
#include "receiver.h"
#include "scheduler.h"
#include "radio.h"

u8 hid_info[4];

DeviceInfo device_info = {.signature = 0x01020304};
u8 link_code = RF_SYNC;
u16 hold_ticks = 2000;
u8 hop_channels[CHANNEL_COUNT] = DEFAULT_HOPS;
u16 startup_delay = 60000;
u32 pair_id = DEFAULT_PAIR_ID;

u16 report_count = 0;
u8 saw_sync = 0;
u16 fast_ticks = 0;
u32 pair_start = 0;
u16 rx_count = 0;
volatile u32 access_id = 0;
u8 last_rssi = 0;
u32 active_tx = 0;
u8 ota_failure = 0, connected = 0, update_enabled = 0;
PacketStats packet_stats = {.tx = 0};
u16 errors = 0, usb_rx_length = 0;
FirstBlock update_first_block = {{0}};
u8 timed_out = 0;
u16 rx_frames = 0;
u32 stats_time = 0, vendor_send_time = 0;
int (*pair_callback)(const u8 *) = 0;
u16 sent_count = 0;
u8 alternate = 0, rssi = 0;
u16 slow_ticks = 0, ota_word = 0;
u32 ota_offset = 0;
u16 links = 0;
u8 usb_tx_pool[4][80] = {{0}};
u32 pairing_time = 0;
u8 last_request = 0;
volatile u8 last_channel = 0;
volatile u32 tx_power_timer = 0;
int power_ctrl_state = 0;
u16 ota_index = 0, timeouts = 0;
TestMode test_mode = {.phase = TONE_IDLE};
u8 usb_ota_running _attribute_aligned_(4) = 0;
u8 *volatile frame = 0;
volatile u8 channel_index = 0;
u16 tx_count = 0;
u32 peer = 0;
u16 rx_bad_checksums = 0, vendor_offset = 0;
u8 confirmations = 0;
u16 busy_count = 0;
u32 last_tick = 0;
u16 fast_frames = 0;
u8 link_phase = 0;
u16 normal_frames = 0;
u8 previous_usb = 0, received = 0;
volatile int idle_time = 0;
u32 smooth_rssi = 0, report_time = 0;
u8 saw_data = 0;
u32 image_file_size = 0;
VendorFrame ep0_report_buffer = {{0}};
u8 ef_pending = 0, repeat_length = 0, dirty_groups = 0;
volatile u8 sent_kind = 0;
u8 last_usb = 0, special_pending = 0, channel_samples = 0, raw_length = 0;
Desktop desktop_reported = {.mouse = 0};
u8 special[40] = {0};
