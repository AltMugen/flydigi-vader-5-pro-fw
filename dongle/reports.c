/* Report caches, desktop input and link status. */
#include "receiver.h"
#include "scheduler.h"

u8 sequence = 0;
u8 raw_cache[XINPUT_SIZE] = {0};
u16 disconnect_delay = 0, secondary_delay = 0;
u8 link_active = 0, next_desktop = 0;
u16 seq_error_streak = 0;
FullInput desktop_input = {.type = 0};
u32 desktop_timer_tick = 0;
u8 input_ready = 0;
