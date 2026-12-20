#ifndef MAIN_USB_POWER_H
#define MAIN_USB_POWER_H

#include "usb/control.h"
#include <stdbool.h>

/* How far the host has brought the device up. The values are the factory
 * image's. */
typedef enum { USB_DETACHED = 0, USB_ATTACHED = 1, USB_ADDRESSED = 4, USB_CONFIGURED = 5 } UsbState;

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

/* Set by the HID class driver on a bus reset and when the host assigns an
 * address or a configuration. */
extern volatile UsbState usb_state;
/* Whether a suspend on the bus puts the controller into low power. When it
 * is false the device answers a suspend by signalling a resume. It is never
 * false in this firmware. */
extern const bool usb_allow_suspend;

UsbResult usb_power_on(void);
void usb_suspend(void);
void usb_resume(ResumeState event);

#endif
