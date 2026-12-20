#ifndef MAIN_USB_TRANSFER_H
#define MAIN_USB_TRANSFER_H

#include <stdint.h>

/* The STAT fields that endpoint 0 gets when the transfer interrupt leaves it.
 * The interrupt reads them from the register, the control code changes them
 * while it handles the packet. */
extern volatile uint16_t ep0_tx, ep0_rx;

void usb_transfer_irq(void);

#endif
