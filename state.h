#ifndef F5_STATE_H
#define F5_STATE_H

#include <stddef.h>
#include "protocol.h"
#include "settings.h"
#include "queue.h"
#include "desktop.h"
#include "packet.h"

/* The first block contains the boot marker at byte 8. */
typedef union {
    u8 bytes[BLOCK_DATA_BYTES];
    struct {
        u8 prefix[8];
        u32 marker;
    };
} FirstBlock;

/* Both arrays are cleared in word-sized stores. */
typedef u16 ChannelCounters[CHANNEL_COUNT] _attribute_aligned_(4);

enum { TONE_IDLE, TONE_START, TONE_RUNNING, TONE_RESTART };
typedef struct {
    u8 state, channel, power, reserved;
} ToneTest;

/* Pairing and link status */
/* unit_id holds the receiver access ID. Its COMMON symbol name affects BSS order. */
extern u32 unit_id, flash_peer_offset, link_tick;
extern u8 radio_link_state, pairing_enabled, pair_flag, peer_id_valid, pair_save_pending;
extern u8 peer_synced, link_waiting, link_seen;
extern u16 active_ticks, connect_timer;
extern u8 previous_path, last_connection_status, startup_pending, link_status_reports;
extern u32 system_notify_time;

/* Channel selection and transmit power */
extern u8 target_channel_index, hop_channels[CHANNEL_COUNT];
extern u8 hop_state, rf_hop_position, rf_hop_phase, hop_holdoff, scan_round_count;
extern ChannelCounters current_misses, rolling_misses;
extern u32 channel_stats_tick;
extern int power_ctrl_state;
extern volatile u32 tx_power_timer;
extern ToneTest emi;

/* Radio transmit and receive */
extern RxBuffer receive_buffer;
extern volatile u32 rx_window;
extern void *volatile rf_tx_source;
extern u8 transmit_state, rf_tx_staged, ef_in_flight, tx_packet_flag, rf_active_frame_type;
extern u8 previous_seq, remote_seq_advanced, last_ef;
extern u32 reply_total, rx_valid_count;
extern volatile u16 peer_miss_count, rx_window_timeouts;
extern u16 rx_bad_checksums, packet_counter[2];
extern u32 sample_start, stats_tick;

/* USB control transfers and firmware updates */
extern VendorFrame ep0_report_buffer;
extern u16 vendor_offset, usb_rx_length;
extern u32 vendor_send_time, session_tick;
extern u8 usb_ota_running, update_enabled, ota_failure;
extern u16 ota_index, ota_word;
extern u32 image_slot, image_file_size, ota_offset;
extern FirstBlock update_first_block _attribute_aligned_(4);

/* UART and USB reports */
extern UartReport uart_rx_frame;
extern u8 default_input_mode, axis_mode;
extern u8 uart_reply_pending;
extern u8 uart_reply_buffer[128], last_uart_input[REPORT_SIZE];
extern Desktop desktop_held, desktop_reported;
extern FullInput desktop_input _attribute_aligned_(4);
extern u32 last_desktop_tick;
extern u8 desktop_dirty_mask, next_desktop;
extern s8 wheel;
extern u8 output_flags, repeat_counter;
extern u32 repeat_time;

/* Radio report cache and queues */
extern u8 short_report[7];
extern Report last_ef_report, ee_cache;
extern u8 ee_group_mask, ee_cache_pending;
extern u8 last_report_length, host_payload_length;
extern u16 report_timeout;
extern Command command_storage[COMMAND_SLOTS], reply_storage[COMMAND_SLOTS];
extern u8 short_command_packets[8][8], usb_tx_pool[4][80];

/* USB endpoints */
extern u8 hid_info[4];

/* Only the periodic reset is visible for these counters. Names give their RAM addresses. */
extern u16 stat_0x842F84, stat_0x842FE0, stat_0x842FE2, stat_0x842FEA, stat_0x842FFA;
extern u16 stat_0x8431DC, stat_0x843954[4], stat_0x843ADA;

#endif
