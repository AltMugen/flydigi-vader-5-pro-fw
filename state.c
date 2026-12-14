/* F5 storage in boot order. Each group shares one zero-filled section. */
#include "compiler.h"
#include "state.h"

#define USB_STATE _attribute_session_(".bss.usb")

USB_STATE u8 configured, idle_rate;
USB_STATE UsbCallback callback_slot;
USB_STATE u16 ep_requested;
USB_STATE u8 interface_delay, hid_protocol;
USB_STATE u16 ep_count;
USB_STATE Setup setup;
USB_STATE u16 ep_remaining;
USB_STATE int ep_error;

#define STATE _attribute_session_(".bss.state")
STATE u16 ep_total;

STATE u16 watchdog_period;
STATE u32 unit_record;
STATE u8 seq_changed, previous_path;
STATE u16 total_misses[10];
STATE u32 score_tick;
STATE u16 channel_misses[10], stat_2f84;
STATE u8 known_peer, vendor_active;
STATE u16 control_index;
STATE int power_state;
STATE u16 tick_window;
STATE u8 scan_round, previous_link, update_error;
STATE u32 update_size;
STATE u16 link_timer;
STATE u8 queue1_storage[8 * 8];
STATE u16 stat_2fe0, stat_2fe2;
STATE u8 link_flag;
STATE u16 update_index, bad_frames, stat_2fea;
STATE u8 link_up;
STATE u32 update_offset;
STATE u8 start_state;
STATE volatile u16 timeout_count;
STATE u8 peer_changed;
STATE u16 stat_2ffa;
STATE u8 countdown;
STATE u32 vendor_tick;
STATE u8 active_kind;
STATE u8 control_data[VENDOR_SIZE];
STATE FirstBlock first_block;
STATE volatile u16 unanswered;
STATE u32 count_start;
STATE u8 handshake;
STATE void *volatile tx_ptr;
STATE u32 system_tick;
STATE u16 update_word;
STATE u32 response_count;
STATE u8 previous_seq;
STATE volatile u32 last_tick;
STATE u8 boost, link_wait, link_seen;
STATE u16 control_count;
STATE u8 remote_seq, channel_idx;
STATE PacketCounts packet_counter;
STATE u8 rx_seen;
STATE u32 state_tick;
STATE u8 link_state;
STATE u32 have_reply;
STATE u8 queue0_storage[4 * 80];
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
STATE u8 data7[7];
STATE u8 ef_cache[REPORT_SIZE];
STATE u8 report_flag, host_size;
STATE u8 data20[20], ee_cache[REPORT_SIZE];
STATE u8 pending20, ee_flags, ef_pending, ee_pending;
STATE u8 command_storage[12 * 39];
STATE u16 report_timer;
STATE u8 reply_storage[12 * 39];
u8 pending7 = 0;

/* The last block shares RAM with SDK common symbols. The unnamed
 * intervals come from distances between observed objects, so their
 * original types and the number of live bytes there are unknown. */
#define BUFFER _attribute_session_(".bss.buffers")
BUFFER u8 output_byte;
BUFFER u8 reserved0[8];
BUFFER u8 feature_bytes[8], endpoint_state[8], config[16], hid_info[4];
BUFFER u32 link_tick;
BUFFER u8 reserved1[32];
BUFFER u8 pair_flag;
BUFFER u32 image_slot;
BUFFER UnitId unit_id;
BUFFER u32 session_tick;
BUFFER u8 reserved2[44];
BUFFER u8 receive_buffer[64];
BUFFER u8 reserved3[48];
BUFFER TxSettings tx_settings;
BUFFER u16 stat_3954[4];
BUFFER u8 reserved4[76];
BUFFER u16 stat_39a8;
BUFFER u8 reserved5[8];
BUFFER u8 previous_report[68];
BUFFER XInputBuffer xinput;
BUFFER InputState input_state;
BUFFER u8 reserved6[24];
BUFFER u8 host_packet[45];
BUFFER u8 reserved7[46];
BUFFER u16 stat_3ada;
