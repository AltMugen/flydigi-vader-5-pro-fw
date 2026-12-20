#ifndef MAIN_USB_HARDWARE_H
#define MAIN_USB_HARDWARE_H

#include "usb/control.h"

enum {
    RESUME_EXTERNAL,
    RESUME_INTERNAL,
    RESUME_DELAYED,
    RESUME_WAIT,
    RESUME_START,
    RESUME_SIGNAL,
    RESUME_OFF,
    RESUME_TICK
};

extern volatile uint32_t usb_state;
extern uint8_t usb_allow_suspend;

void usb_hardware_init(void);
void usb_interrupt(void);
void usb_enable_interrupts(void);
void usb_read_serial(void);
UsbResult usb_power_on(void);
void usb_suspend(void);
void usb_resume(uint8_t event);

#endif
