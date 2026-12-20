#ifndef MAIN_USB_STANDARD_H
#define MAIN_USB_STANDARD_H

#include "usb/control.h"

/* The standard device requests. A UsbCopy routine supplies the data of a GET
 * request; the others carry out a request without data. */
uint8_t *usb_get_configuration(uint16_t size);
uint8_t *usb_get_interface(uint16_t size);
uint8_t *usb_get_status(uint16_t size);
UsbResult usb_set_configuration(void);
UsbResult usb_set_interface(void);
UsbResult usb_clear_feature(void);
UsbResult usb_set_endpoint_feature(void);
uint8_t *usb_descriptor(uint16_t size, const UsbDescriptor *descriptor);

#endif
