#include "scheduler.h"
#include "reports.h"

/* Host output and feedback timing. */
MotionState motion_state = MOTION_IDLE;
u32 motion_first_tick = 0;
u16 input_expiry_ticks = 0;

volatile u8 staged = 0;
u8 usb_report_len = 0, rumble_counter = 0;
u8 special_output_length = 0, output_frame_length = 0;
u16 remaining_repeats = 0;

u8 default_input_mode = 1;
