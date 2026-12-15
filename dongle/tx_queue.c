#include "scheduler.h"
#include "reports.h"

/* Outbound commands, reply selection and transmission state. */
volatile u8 stage_ready = 0;
volatile u8 next_available = 0;
volatile u8 next_command_token = 0;
volatile u8 stage_sequence = 0, last_sent_sequence = 0;

u32 motion_tick = 0, motion_step_tick = 0;
s8 wheel = 0;

static Command radio_tx_pool[COMMAND_SLOTS] = {{.length = 0}};
Queue radio_tx_queue = QUEUE_INIT(radio_tx_pool);
