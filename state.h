#ifndef F5_STATE_H
#define F5_STATE_H

#include <stddef.h>
#include "protocol.h"
#include "settings.h"
#include "queue.h"
#include "desktop.h"
#include "packet.h"

typedef union {
    u8 bytes[16];
    u32 words[4];
} FirstBlock;

/* Both arrays are cleared in word-sized stores. */
typedef u16 ChannelCounters[CHANNEL_COUNT] _attribute_aligned_(4);

/* Radio link and update state */
extern u32 unit_record;
extern u8 seq_changed, previous_path;
extern ChannelCounters total_misses;
extern u32 score_tick;
extern ChannelCounters channel_misses;
extern u16 stat_2f84;
extern u8 known_peer, vendor_active;
extern u16 control_index;
extern int power_state;
extern u16 tick_window;
extern u8 scan_round, previous_link, update_error;
extern u32 update_size;
extern u16 link_timer;
extern u8 short_storage[8][8];
extern u16 stat_2fe0, stat_2fe2;
extern u8 link_flag;
extern u16 update_index, bad_frames, stat_2fea;
extern u8 link_up;
extern u32 update_offset;
extern u8 start_state;
extern volatile u16 timeout_count;
extern u8 peer_changed;
extern u16 stat_2ffa;
extern u8 hop_countdown;
extern u32 vendor_tick;
extern u8 active_kind;
extern VendorFrame control_data;
extern FirstBlock first_block _attribute_aligned_(4);
extern volatile u16 unanswered;
extern u32 count_start;
extern u8 hop_state;
extern void *volatile tx_ptr;
extern u32 system_tick;
extern u16 update_word;
extern u32 response_count;
extern u8 previous_seq;
extern volatile u32 last_tick;
extern u8 hop_toggle, link_wait, link_seen;
extern u16 control_count;
extern u8 remote_seq, channel_idx;
extern u16 packet_counter[2];
extern u8 rx_seen;
extern u32 state_tick;
extern u8 link_state;
extern u32 have_reply;
extern u8 usb_tx_storage[4][80];
extern u32 stats_tick;
extern u16 stat_31dc;
extern u8 emi_state[4];
extern u8 tx_phase, pairing_enabled, system_ready;
extern u16 stat_31e8;
extern u8 update_active, sending_ef, ready;
extern u32 accepted_count;

/* UART and USB reports */
extern UartReport uart_rx_frame;
extern u8 uart_status, uart_reply_pending;
extern u8 uart_reply_buffer[128], last_uart_input[REPORT_SIZE];
extern Desktop desktop_held, desktop_reported;
extern FullInput desktop_input _attribute_aligned_(4);
extern u32 last_desktop_tick;
extern u8 desktop_dirty_mask, next_desktop;
extern s8 wheel;
extern u8 output_copy[REPORT_SIZE], output_flags, repeat_counter;
extern u32 output_start_tick, repeat_time;

/* Radio report cache and queues */
extern u8 short_report[7];
extern Report last_ef_report, ee_cache;
extern u8 ee_group_mask, ee_cache_pending;
extern u8 last_report_length, host_payload_length;
extern u16 report_timeout;
extern Command command_storage[12], reply_storage[12];

/* Shared buffers and counters */
extern u8 output_byte;
extern u8 feature_bytes[8], endpoint_state[8], hid_info[4];
extern u32 link_tick;
extern u8 pair_flag;
extern u32 image_slot;
extern u32 unit_id;
extern u32 session_tick;
extern RxBuffer receive_buffer;
extern u16 stat_3954[4];
extern u16 stat_39a8;
extern u8 previous_report[];
extern u16 stat_3ada;

#endif
