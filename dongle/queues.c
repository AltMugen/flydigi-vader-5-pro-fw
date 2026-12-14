#include "scheduler.h"

u8 ef_data[40];
u8 reserved_after_ef[4];

u8 axis_mode = 2;
volatile u8 staged_slot = NO_SLOT;
Queue radio_command_queue = QUEUE_INIT(command_storage);
u8 default_input_mode = 1;
Queue uart_reply_queue = QUEUE_INIT(reply_storage);
volatile u8 sent_slot = NO_SLOT, next_slot = NO_SLOT;
