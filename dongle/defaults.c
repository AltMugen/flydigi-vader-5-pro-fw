/* Pairing, radio test and update state. */
#include "receiver.h"
#include "test_mode.h"

u16 update_transfer_index = 0;
u8 usb_ota_running = 0;
ToneTest tone_test = {.state = TONE_IDLE};
u16 stats_slot_06 = 0;

u8 reserved_after_id[28];
u8 pair_state;
