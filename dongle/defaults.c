#include "receiver.h"

u8 reserved_after_id[28];
u8 pair_state;

u16 timer_period = 1000;
u8 phase = TX_WAIT_REPLY;
Queue usb_tx_queue = QUEUE_INIT(usb_tx_pool);
u8 pairing = 1;
volatile u8 hop_option = HOP_TOGGLE_BIT;
