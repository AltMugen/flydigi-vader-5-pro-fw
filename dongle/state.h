#ifndef F5_STATE_H
#define F5_STATE_H

#include "protocol.h"
#include "queue.h"
#include "update.h"
#include "desktop.h"

extern int power_ctrl_state;
extern volatile u32 tx_power_timer;
extern u16 rx_bad_checksums;

extern u8 default_input_mode, axis_filter_mode, last_report_length;

#endif
