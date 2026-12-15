#include "io_stats.h"
#include "scheduler.h"
#include "reports.h"

/* Desktop and motor timers, channel samples and command selection. */
u32 last_desktop_tick = 0, repeat_tick = 0;
DiagnosticReport channel_stats_report = {{0}};
volatile u8 sent_command_slot = NO_SLOT, next_command_slot = NO_SLOT;

/* Reset by the one-second statistics window. */
u16 usb_counter;
