#include "receiver.h"
#include "scheduler.h"

u8 axis_mode = 2;

/* Queue descriptors point to the receiver storage defined below. */
volatile u8 staged_slot = NO_SLOT;
Queue radio_command_queue = QUEUE_INIT(command_storage);
u8 default_input_mode = 1;
Queue uart_reply_queue = QUEUE_INIT(reply_storage);
volatile u8 sent_slot = NO_SLOT, next_slot = NO_SLOT;

u8 last_gamepad[XINPUT_SIZE] = {0};
u8 sequence = 0;
u8 last_raw[XINPUT_SIZE] = {0};
u16 disconnect_delay = 0, secondary_timer = 0;
u8 link_active = 0, next_desktop = 0;
u16 sequence_errors = 0;
FullInput desktop_input = {.type = 0};
u32 desktop_tick = 0;
u8 input_ready = 0;
Command command_storage[COMMAND_SLOTS] = {{.length = 0}};
volatile u8 staged_ready = 0;
u32 motion_time = 0;
volatile u8 next_ready = 0;
u32 repeat_time_ms = 0;
volatile u8 next_token = 0;
s8 wheel = 0;
volatile u8 staged_sequence = 0, sent_sequence = 0;
u8 mode_delay = MOTION_IDLE, host_length = 0, repeat_ticks = 0;
u16 report_delay = 0;
volatile u8 staged = 0;
u32 first_motion = 0;
u8 special_length = 0, output_length = 0;
u16 repeat_count = 0;
Desktop desktop_held = {.mouse = 0};
u8 version_pending = 0;
u8 version_report[REPORT_SIZE] = {0};
u32 channel_tick = 0;
u8 reconnect_step = 0, idle_reports = 0;
volatile u8 next_kind = 0;
Command reply_storage[COMMAND_SLOTS] = {{.length = 0}};
StickState previous_axes = {.values = {0}};
u8 step = 0;
volatile u8 staged_kind = 0;
u8 last_report_length = 0;
volatile u8 sent_token = 0, staged_token = 0;
u8 desktop_dirty_mask = 0;
StickState current_axes = {.values = {0}};
u32 last_desktop_tick = 0, repeat_tick = 0;
u8 channel_report[REPORT_SIZE] = {0};

InputBuffer input_buffer;
u8 secondary[REPLY_CAPACITY];
