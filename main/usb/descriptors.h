#ifndef MAIN_USB_DESCRIPTORS_H
#define MAIN_USB_DESCRIPTORS_H

#include "usb/control.h"

extern const uint8_t device_descriptor[18], config_descriptor[27], hid_report_descriptor[103];
extern const uint8_t manufacturer_descriptor[18], product_descriptor[44], language_descriptor[4];

extern const UsbDescriptor hid_strings[5], hid_report, hid_config, hid_device;
/* What the control code calls in the HID class driver. */
extern const UsbRequests hid_requests;
extern const UsbProperties hid_properties;
extern const UsbLimits usb_limits;

/* Puts the unique device ID into the serial number string descriptor. */
void usb_read_serial(void);

#endif
