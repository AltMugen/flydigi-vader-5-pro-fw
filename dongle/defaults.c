#include "receiver.h"
#include "test_mode.h"

u16 update_transfer_index = 0;
u16 interval_io_slot_06 = 0;
ToneTest emi = {.state = TONE_IDLE};
u8 usb_ota_running = 0;

u8 reserved_after_id[28];
u8 pair_state;

u16 timer_period = 1000;
u8 phase = TX_WAIT_REPLY;
Queue usb_tx_queue = QUEUE_INIT(usb_tx_pool);
