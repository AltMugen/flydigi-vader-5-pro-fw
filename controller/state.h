#ifndef F5_STATE_H
#define F5_STATE_H

#include <stddef.h>
#include "protocol.h"
#include "hopping.h"
#include "settings.h"
#include "queue.h"
#include "update.h"
#include "desktop.h"
#include "packet.h"
#include "io_stats.h"

typedef enum {
    PATH_UNSET, PATH_DIRECT_USB, PATH_USB_IRQ, PATH_GPIO, PATH_STARTUP
} DesktopPath;

/* Constants for the EE/F0 link report sent over UART. */
enum { TRANSPORT_USB = 1, TRANSPORT_RADIO = 2 };
enum { PEER_UNSYNCED, PEER_SYNCED, PEER_UNAVAILABLE };

typedef enum { LINK_INITIAL = 0, LINK_PAIRING = 2, LINK_PAIRED = 3 } RadioLinkState;
typedef enum { STATUS_UNSET, STATUS_UNSYNCED, STATUS_PAIRING, STATUS_SYNCED } ConnectionStatus;
STATIC_ASSERT(controller_states, sizeof(DesktopPath) == 1 && sizeof(RadioLinkState) == 1 &&
                                     sizeof(ConnectionStatus) == 1);

/* Channel changes take effect after the receiver acknowledges the request. */
typedef enum {
    HOP_IDLE = 0,
    HOP_MONITOR = 1,
    HOP_REQUEST = 2,
    HOP_COOLDOWN = 3,
    HOP_START_DELAY = 16,
    HOP_SYNC = 17
} HopState;
STATIC_ASSERT(hop_state_size, sizeof(HopState) == 1);

/* Slots 0, 3 and 6 never participate in channel rotation. */
#define IS_FIXED_HOP(i) ((i) == 0 || (i) == 3 || (i) == 6)

enum { RF_VERSION_LO = 0x48, RF_VERSION_HI = 0x10 };

/* UART DMA uses a 4-byte length followed by a 128-byte buffer. */
typedef struct _attribute_aligned_(4) {
    u32 n;
    u8 payload[128];
} UartReport;

STATIC_ASSERT(uart_dma_layout, sizeof(UartReport) == 132 && offsetof(UartReport, payload) == 4);
extern Queue short_queue;
extern Queue radio_command_queue;
extern DesktopPath desktop_active;

/* Pairing and link status */
extern u32 paired_receiver_id, flash_peer_offset, link_tick;
extern RadioLinkState radio_link_state;
extern u8 pairing_enabled;
extern u8 peer_synced, link_waiting, link_seen;
extern u16 active_ticks, connect_timer;
extern u8 startup_pending, link_status_reports;
extern u32 system_notify_time;

/* Channel selection and transmit power */
extern u8 target_channel_index;
extern HopState hop_state;
extern u8 rf_hop_position, rf_hop_phase, hop_holdoff;
extern u16 current_misses[CHANNEL_COUNT];
extern int power_ctrl_state;
extern volatile u32 tx_power_timer;

/* Radio transmit and receive */
extern RxBuffer receive_buffer;
extern volatile u32 rx_window;
extern void *volatile rf_tx_source;
extern TxPhase transmit_state;
extern u8 rf_tx_staged, ef_in_flight, tx_packet_flag;
extern u8 remote_seq_advanced, last_ef;
extern u32 reply_total, rx_valid_count;
extern volatile u16 rx_window_timeouts;
extern u16 rx_bad_checksums;
extern PacketCounts packet_counter;
extern u32 sample_start;

/* UART and USB reports */
extern UartReport uart_rx_frame;
extern u8 default_input_mode, axis_mode;
extern u8 uart_reply_pending;
extern u8 uart_reply_buffer[128], last_uart_input[REPORT_SIZE];

/* Radio report cache and queues */
extern u8 short_report[7];
extern u8 last_report_length;
extern u16 report_timeout;

/* Suffixes count halfword stores in the one-second reset, starting at
 * zero. The first seven are shared. Slot 10 clears rx_bad_checksums.
 * No increments are known for the other six counters. */
extern u16 event_count_07, event_count_08;
extern u16 unknown_interval_value_11, unknown_interval_value_12, unknown_interval_value_13;

#endif
