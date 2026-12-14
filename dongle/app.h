#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"
#include "usb_device.h"

/* Radio setup and test mode. */
void radio_power(void);
void configure_timing_b0(void);
void configure_timing_a4(void);
void single_tone(u8 level, signed char channel);

/* USB endpoints and report scheduling. */
int send_ep2(const u8 *src, u8 n);
int report_changed(const u8 *report, u8 n);
void desktop_timer(void);

#endif
