/* Stick samples and report state. */
#include "receiver.h"
#include "scheduler.h"

StickState previous_axes = {.values = {0}};
u8 motion_step_count = 0;
volatile u8 staged_kind = REPLY_NONE;
u8 last_radio_length = 0;
volatile u8 sent_token = 0, staged_slot_token = 0;
u8 desktop_dirty_mask = 0;
StickState stick_positions = {.values = {0}};
