#ifndef F5_CYCLE_H
#define F5_CYCLE_H
#include "settings.h"

/* Main loop and the periodic status reports to the main MCU. */
extern u8 startup_pending, link_status_reports;
extern u32 system_notify_time, sample_start;

void run_cycle(void);
/* Ask the receiver to clear its packet counters and start a new sample. */
void restart_packet_counts(ControllerCountState next);

#endif
