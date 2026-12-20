#ifndef MAIN_USB_DEVICE_H
#define MAIN_USB_DEVICE_H

#include "usb/control.h"

/* Called when a packet completes on endpoints 1 to 7. The loader uses none. */
extern const UsbCallback usb_in_handlers[7], usb_out_handlers[7];
/* The interrupt status register as the interrupt in progress last read it. */
extern volatile uint16_t usb_irq;
/* Counts start-of-frame interrupts. Kept from the factory image, unused. */
extern volatile uint8_t usb_frames;
/* The serial number string descriptor, filled in from the unique device ID. */
extern uint8_t usb_serial[26];

void usb_hardware_init(void);
void usb_interrupt(void);
/* Enables exactly these interrupt sources in the controller. The other bits of
 * the control register are cleared: its resets and low power. */
void usb_set_interrupts(uint16_t sources);
void usb_enable_interrupts(void);
void usb_read_serial(void);

#endif
