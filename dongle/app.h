#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"
#include "usb_device.h"

/* Radio setup and test mode. */
void radio_power(void);
void single_tone(u8 level, signed char channel);

#endif
