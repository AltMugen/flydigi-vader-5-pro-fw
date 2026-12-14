#include "receiver.h"
#include "scheduler.h"

/* Keep the two groups in declaration order, including the explicit zeros.
 * The SDK startup copies .data and clears .bss. */
#define REPORT_DATA _attribute_session_(".data.reports")
#define REPORT_BSS _attribute_session_(".bss.reports")

REPORT_DATA u8 axis_mode = 2;

/* Queue descriptors point to the receiver storage defined below. */
REPORT_DATA volatile u8 staged_slot = NO_SLOT;
REPORT_DATA Queue radio_command_queue = QUEUE_INIT(command_storage);
REPORT_DATA u8 default_input_mode = 1;
REPORT_DATA Queue uart_reply_queue = QUEUE_INIT(reply_storage);
REPORT_DATA volatile u8 sent_slot = NO_SLOT, next_slot = NO_SLOT;

REPORT_BSS u8 last_gamepad[XINPUT_SIZE] = {0};
REPORT_BSS u8 sequence = 0;
REPORT_BSS u8 last_raw[XINPUT_SIZE] = {0};
REPORT_BSS u16 disconnect_delay = 0, secondary_timer = 0;
REPORT_BSS u8 link_active = 0, next_desktop = 0;
REPORT_BSS u16 sequence_errors = 0;
REPORT_BSS FullInput desktop_input = {.type = 0};
REPORT_BSS u32 desktop_tick = 0;
REPORT_BSS u8 input_ready = 0;

REPORT_BSS Command command_storage[COMMAND_SLOTS] = {{.length = 0}};
REPORT_BSS volatile u8 staged_ready = 0;
REPORT_BSS u32 motion_time = 0;
REPORT_BSS volatile u8 next_ready = 0;
REPORT_BSS u32 repeat_time_ms = 0;
REPORT_BSS volatile u8 next_token = 0;
REPORT_BSS s8 wheel = 0;
REPORT_BSS volatile u8 staged_sequence = 0, sent_sequence = 0;
REPORT_BSS u8 mode_delay = MOTION_IDLE, host_length = 0, repeat_ticks = 0;
REPORT_BSS u16 report_delay = 0;
REPORT_BSS volatile u8 staged = 0;
REPORT_BSS u32 first_motion = 0;
REPORT_BSS u8 special_length = 0, output_length = 0;
REPORT_BSS u16 repeat_count = 0;
REPORT_BSS Desktop desktop_held = {.mouse = 0};
REPORT_BSS u8 version_pending = 0;
REPORT_BSS u8 version_report[REPORT_SIZE] = {0};
REPORT_BSS u32 channel_tick = 0;
REPORT_BSS u8 reconnect_step = 0, idle_reports = 0;
REPORT_BSS volatile u8 next_kind = 0;

REPORT_BSS Command reply_storage[COMMAND_SLOTS] = {{.length = 0}};
REPORT_BSS StickState previous_axes = {.values = {0}};
REPORT_BSS u8 step = 0;
REPORT_BSS volatile u8 staged_kind = 0;
REPORT_BSS u8 last_report_length = 0;
REPORT_BSS volatile u8 sent_token = 0, staged_token = 0;
REPORT_BSS u8 desktop_dirty_mask = 0;
REPORT_BSS StickState current_axes = {.values = {0}};
REPORT_BSS u32 last_desktop_tick = 0, repeat_tick = 0;
REPORT_BSS DiagnosticReport channel_report = {{0}};

InputBuffer input_buffer;
u8 secondary[REPLY_CAPACITY];
