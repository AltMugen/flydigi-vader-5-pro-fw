#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

/* Input cache and link status. */
u8 sequence = 0;
u8 raw_cache[XINPUT_SIZE] = {0};
u16 disconnect_delay = 0, secondary_delay = 0;
u8 link_active = 0, next_desktop = 0;
u16 seq_error_streak = 0;
FullInput desktop_input = {.type = 0};
u32 desktop_timer_tick = 0;
u8 input_ready = 0;

/* Outbound commands, reply selection and transmission state. */
static Command radio_tx_pool[COMMAND_SLOTS] = {{.length = 0}};
Queue radio_tx_queue = QUEUE_INIT(radio_tx_pool);

volatile u8 stage_ready = 0;
u32 motion_tick = 0;
volatile u8 next_available = 0;
u32 motion_step_tick = 0;
volatile u8 next_command_token = 0;
s8 wheel = 0;
volatile u8 stage_sequence = 0, last_sent_sequence = 0;

/* Host output and feedback timing. */
MotionState motion_state = MOTION_IDLE;
u8 usb_report_len = 0, rumble_counter = 0;
u16 input_expiry_ticks = 0;
volatile u8 staged = 0;
u32 motion_first_tick = 0;
u8 special_output_length = 0, output_frame_length = 0;
u16 remaining_repeats = 0;

u8 default_input_mode = 1;

/* Device and diagnostic responses sent to USB. */
Desktop desktop_held = {.mouse = 0};
u8 version_reply_needed = 0;
VersionReply version_buffer = {{0}};
u32 channel_report_tick = 0;
ReconnectState reconnect_state = RECONNECT_IDLE;
u8 desktop_idle_frames = 0;
volatile ReplyKind next_kind = REPLY_NONE;

static Command usb_reply_pool[COMMAND_SLOTS] = {{.length = 0}};
Queue usb_reply_queue = QUEUE_INIT(usb_reply_pool);

/* Stick samples and report state. */
StickState previous_axes = {.values = {0}};
u8 motion_step_count = 0;
volatile ReplyKind staged_kind = REPLY_NONE;
u8 last_radio_length = 0;
volatile u8 sent_token = 0, staged_slot_token = 0;
u8 desktop_dirty_mask = 0;
StickState stick_positions = {.values = {0}};

/* Desktop and motor timers, channel samples and command selection. */
u32 last_desktop_tick = 0, repeat_tick = 0;
DiagnosticReport channel_stats_report = {{0}};
volatile u8 sent_command_slot = NO_SLOT, next_command_slot = NO_SLOT;

/* Reset by the one-second statistics window. */
u16 usb_counter;
