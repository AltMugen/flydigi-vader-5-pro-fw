#ifndef F5_STATE_H
#define F5_STATE_H

#include <stddef.h>
#include "protocol.h"
#include "rf_layout.h"
#include "desktop.h"
#include "packet.h"

typedef struct __attribute__((aligned(4))) {
    u8 type, request;
    u16 value, index, length;
} Setup;

typedef struct __attribute__((may_alias)) {
    u8 id, len, buttons_lo, buttons_hi, lt, rt;
    u16 axes[4];
    u8 tail[6];
} WireXReport;
typedef WireXReport XReport __attribute__((aligned(4)));

typedef char check_axis_offset[offsetof(WireXReport, axes) == 6 ? 1 : -1];
typedef char report_size[sizeof(XReport) == XINPUT_SIZE ? 1 : -1];

/* Names refer to the bytes touched by make_xinput and extend_xinput.
 * The offsets of the unknown extension fields refer to the input state.
 * The report begins with 20 bytes, but the allocated buffer is larger.
 */
typedef struct {
    u8 unknown00[4], extra04[4];
    u16 lx, ly, rx, ry;
    u8 extra16[4], unknown20[8], extra28[3], unknown31[2];
    u16 unknown33;
    u8 unknown35;
    u8 lt, rt, extra38[2], buttons_lo, buttons_hi;
    u8 unknown42[2], mode, tail[12];
} InputState;

typedef struct {
    u8 id, length, buttons_lo, buttons_hi, lt, rt;
    u8 lx[2], ly[2], rx[2], ry[2];
    u8 extra28[3], extra04[4], extra16[4], extra38[2];
    u8 tail[18];
} XInputBuffer;

typedef char check_report_size[sizeof(XInputBuffer) == 45 ? 1 : -1];
typedef char check_state_buttons[offsetof(InputState, buttons_lo) == 40 ? 1 : -1];

typedef union {
    u8 bytes[16];
    u32 words[4];
} FirstBlock;

/* USB control endpoint */
extern u8 configured, idle_rate;
extern UsbCallback callback_slot;
extern u16 ep_requested;
extern u8 interface_delay, hid_protocol;
extern u16 ep_count;
extern Setup setup;
extern u16 ep_remaining;
extern int ep_error;
extern u16 ep_total;

/* Radio link and update state */
extern u16 watchdog_period;
extern u32 unit_record;
extern u8 seq_changed, previous_path;
extern u16 total_misses[10] __attribute__((aligned(4)));
extern u32 score_tick;
extern u16 channel_misses[10] __attribute__((aligned(4))), stat_2f84;
extern u8 known_peer, vendor_active;
extern u16 control_index;
extern int power_state;
extern u16 tick_window;
extern u8 scan_round, previous_link, update_error;
extern u32 update_size;
extern u16 link_timer;
extern u8 queue1_storage[8 * 8];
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
extern PacketCounts packet_counter;
extern u8 rx_seen;
extern u32 state_tick;
extern u8 link_state;
extern u32 have_reply;
extern u8 queue0_storage[4 * 80];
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
extern u8 data7[7];
extern u8 ef_cache[REPORT_SIZE];
extern u8 report_flag, host_size;
extern u8 data20[20], ee_cache[REPORT_SIZE];
extern u8 pending20, ee_flags, ef_pending, ee_pending;
extern u8 command_storage[12 * 39];
extern u16 report_timer;
extern u8 reply_storage[12 * 39];
extern u8 pending7;

/* Buffers following the SDK ADC state */
extern u8 output_byte;
extern u8 reserved0[8];
extern u8 feature_bytes[8], endpoint_state[8], config[16], hid_info[4];
extern u32 link_tick;
extern u8 reserved1[32];
extern u8 pair_flag;
extern u32 image_slot;
extern UnitId unit_id;
extern u32 session_tick;
extern u8 reserved2[44];
extern u8 receive_buffer[64];
extern u8 reserved3[48];
extern TxSettings tx_settings;
extern u16 stat_3954[4];
extern u8 reserved4[76];
extern u16 stat_39a8;
extern u8 reserved5[8];
extern u8 previous_report[];
extern XInputBuffer xinput __attribute__((aligned(4)));
extern InputState input_state __attribute__((aligned(4)));
extern u8 reserved6[24];
extern u8 host_packet[45] __attribute__((aligned(4)));
extern u8 reserved7[46];
extern u16 stat_3ada;

#endif
