#ifndef MAIN_USB_POWER_H
#define MAIN_USB_POWER_H

#include "usb/control.h"
#include <stdbool.h>

/* The steps of leaving suspend. usb_resume() takes one as the event that
 * starts a sequence, or RESUME_TICK to advance the sequence in progress. */
typedef enum {
    RESUME_EXTERNAL, /* the host woke the bus */
    RESUME_INTERNAL, /* the device wakes the host */
    RESUME_DELAYED,  /* a suspend was refused: signal a resume two ticks later */
    RESUME_WAIT,     /* counting those ticks */
    RESUME_START,    /* start driving the resume signal */
    RESUME_SIGNAL,   /* driving it for ten ticks */
    RESUME_OFF,      /* nothing in progress */
    RESUME_TICK      /* an event only: the tick of an expected start of frame */
} ResumeState;

/* Whether a suspend on the bus puts the controller into low power. When it
 * is false the device answers a suspend by signalling a resume. It is never
 * false in this firmware. */
extern const bool usb_allow_suspend;

UsbResult usb_power_on(void);
void usb_suspend(void);
void usb_resume(ResumeState event);

#endif
