/* Receiver timing, pairing and transfer state in RAM order. */
#include "receiver.h"
#include "reports.h"
#include "test_mode.h"

u8 link_tick_ready = 0;
u16 rx_valid_total = 0;
u32 stats_start_tick = 0, vendor_send_time = 0;

int (*pair_callback)(const PairPacket *) = 0;
u16 sent_total = 0;
u8 alternate = 0, last_rx_rssi = 0;
u16 slow_ticks = 0, ota_word = 0;

u32 ota_offset = 0;
u16 link_events = 0;

VendorTxPool usb_tx_pool = {{0}};
u32 pairing_time = 0;
u8 last_request = 0;

volatile u8 last_channel = 0;
volatile u32 tx_power_timer = 0;
int power_ctrl_state = 0;

u16 update_transfer_index = 0;
u16 interval_io_slot_06 = 0;
ToneTest emi = {.state = TONE_IDLE};
u8 usb_ota_running = 0;

u8 reserved_after_id[28];
u8 pair_state;

u16 timer_period = 1000;
TxPhase phase = TX_WAIT_REPLY;
Queue usb_tx_queue = QUEUE_INIT(usb_tx_pool);
