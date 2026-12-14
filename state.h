#ifndef F5_STATE_H
#define F5_STATE_H

#include <stddef.h>
#include "protocol.h"
#include "rf_layout.h"
#include "desktop.h"
#include "packet.h"

typedef struct __attribute__((may_alias)) {
    u8 id, len, buttons_lo, buttons_hi, lt, rt;
    u16 axes[4];
    u8 tail[6];
} WireXReport;
typedef WireXReport XReport __attribute__((aligned(4)));

typedef char check_axis_offset[offsetof(WireXReport, axes) == 6 ? 1 : -1];
typedef char report_size[sizeof(XReport) == XINPUT_SIZE ? 1 : -1];

typedef union {
    u8 bytes[16];
    u32 words[4];
} FirstBlock;

/* Both arrays are cleared in word-sized stores. */
typedef u16 ChannelCounters[CHANNEL_COUNT] __attribute__((aligned(4)));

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
extern u8 countdown;
extern u32 vendor_tick;
extern u8 active_kind;
extern u8 control_data[VENDOR_SIZE];
extern FirstBlock first_block __attribute__((aligned(4)));
extern volatile u16 unanswered;
extern u32 count_start;
extern u8 handshake;
extern void *volatile tx_ptr;
extern u32 system_tick;
extern u16 update_word;
extern u32 response_count;
extern u8 previous_seq;
extern volatile u32 last_tick;
extern u8 boost, link_wait, link_seen;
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

/* UART and report queues */
extern u8 uart_status;
extern u32 last_desktop_tick;
extern u8 last_uart[REPORT_SIZE];
extern FullInput desktop_data __attribute__((aligned(4)));
extern u8 output_copy[REPORT_SIZE];
extern u8 desktop_pending;
extern u32 output_since;
extern Desktop held;
extern u8 next_desktop;
extern s8 wheel;
extern Desktop last_sent;
extern u8 output_tick;
extern u32 output_time;
extern u8 reply_packet[128];
extern u8 output_flags;
extern UartReport uart_in;
extern u8 reply_pending;
extern UartReport uart_out;
extern XReport last_xinput;
extern u8 short_data[7];
extern Report ef_cache;
extern u8 report_flag, host_size;
extern u8 xinput_data[XINPUT_SIZE];
extern Report ee_cache;
extern u8 ee_group_mask, ee_cache_pending;
extern u8 command_storage[12][39];
extern u16 report_timeout;
extern u8 reply_storage[12][39];

/* Shared buffers and counters */
extern u8 output_byte;
extern u8 feature_bytes[8], endpoint_state[8], app_config[16], hid_info[4];
extern u32 link_tick;
extern u8 pair_flag;
extern u32 image_slot;
extern u32 unit_id;
extern u32 session_tick;
extern u8 receive_buffer[64];
extern TxSettings tx_settings;
extern u16 stat_3954[4];
extern u16 stat_39a8;
extern u8 previous_report[];
extern u16 stat_3ada;

#endif
