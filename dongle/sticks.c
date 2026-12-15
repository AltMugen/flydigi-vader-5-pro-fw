#include "scheduler.h"
#include "reports.h"

/* Stick samples and report state. */
StickState previous_axes = {.values = {0}};
StickState stick_positions = {.values = {0}};
u8 motion_step_count = 0;
u8 last_radio_length = 0;
u8 desktop_dirty_mask = 0;

volatile ReplyKind staged_kind = REPLY_NONE;
volatile u8 sent_token = 0, staged_slot_token = 0;
