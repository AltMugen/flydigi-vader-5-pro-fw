#ifndef F5_FEEDBACK_H
#define F5_FEEDBACK_H
#include "status.h"

extern u16 remaining_repeats;

void usb_changed(UsbStatus status);
void queue_output(u8 enabled);
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2);
void service_repeat(void);
void reset_feedback(void);
/* Caller has disabled interrupts. */
void cancel_legacy_rumble(void);

#endif
