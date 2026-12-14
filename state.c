/* Shared F5 state. Tentative definitions use COMMON. The initialized state shares a BSS section. */
#include "compiler.h"
#include "state.h"

u8 reserved_after_link_tick[32];
u8 pair_flag;
u32 image_slot;
u32 unit_id;
u32 session_tick;

#define STATE _attribute_session_(".bss.state")

STATE u32 unit_record;
STATE u8 seq_changed, previous_path;
STATE ChannelCounters total_misses;
STATE u32 score_tick;
STATE ChannelCounters channel_misses;
STATE u16 stat_2f84;
STATE u8 known_peer, vendor_active;
STATE u16 control_index;
STATE int power_state;
STATE u16 tick_window;
STATE u8 scan_round, previous_link, update_error;
STATE u32 update_size;
STATE u16 link_timer;
STATE u8 short_storage[8][8];
STATE u16 stat_2fe0, stat_2fe2;
STATE u8 link_flag;
STATE u16 update_index, bad_frames, stat_2fea;
STATE u8 link_up;
STATE u32 update_offset;
STATE u8 start_state;
STATE volatile u16 timeout_count;
STATE u8 peer_changed;
STATE u16 stat_2ffa;
STATE u8 hop_countdown;
STATE u32 vendor_tick;
STATE u8 active_kind;
STATE VendorFrame control_data;
STATE FirstBlock first_block;
STATE volatile u16 unanswered;
STATE u32 count_start;
STATE u8 hop_state;
STATE void *volatile tx_ptr;
STATE u32 system_tick;
STATE u16 update_word;
STATE u32 response_count;
STATE u8 previous_seq;
STATE volatile u32 last_tick;
STATE u8 hop_toggle, link_wait, link_seen;
STATE u16 control_count;
STATE u8 remote_seq, channel_idx;
STATE u16 packet_counter[2];
STATE u8 rx_seen;
STATE u32 state_tick;
STATE u8 link_state;
STATE u32 have_reply;
STATE u8 usb_tx_storage[4][80];
STATE u32 stats_tick;
STATE u16 stat_31dc;
STATE u8 emi_state[4];
STATE u8 tx_phase, pairing_enabled, system_ready;
STATE u16 stat_31e8;
STATE u8 update_active, sending_ef, ready;
STATE u32 accepted_count;

STATE u8 uart_status;
STATE u32 last_desktop_tick;
STATE u8 last_uart[REPORT_SIZE];
STATE FullInput desktop_data;
STATE u8 output_copy[REPORT_SIZE];
STATE u8 desktop_pending;
STATE u32 output_since;
STATE Desktop held;
STATE u8 next_desktop;
STATE s8 wheel;
STATE Desktop last_sent;
STATE u8 output_tick;
STATE u32 output_time;
STATE u8 reply_packet[128];
STATE u8 output_flags;
STATE UartReport uart_in;
STATE u8 reply_pending;
STATE UartReport uart_out;
STATE XReport last_xinput;
STATE u8 short_data[7];
STATE Report ef_cache;
STATE u8 report_flag, host_size;
STATE u8 xinput_data[XINPUT_SIZE];
