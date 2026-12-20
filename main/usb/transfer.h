#ifndef MAIN_USB_TRANSFER_H
#define MAIN_USB_TRANSFER_H

#include <stdint.h>

/* Handles the completed packets and returns the interrupt status register as
 * it was last read. */
uint16_t usb_transfer_irq(void);

#endif
