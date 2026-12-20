#ifndef MAIN_USB_DESCRIPTORS_H
#define MAIN_USB_DESCRIPTORS_H

#include "usb/control.h"

extern const uint8_t device_descriptor[18], config_descriptor[27], hid_report_descriptor[103];
extern const uint8_t manufacturer_descriptor[18], product_descriptor[44], language_descriptor[4];
extern const uint8_t hid_set_report_index[5];
extern const uint8_t hid_report_sizes[5];

extern UsbDescriptor hid_strings[5], hid_report, hid_config, hid_device;
/* What the control code calls in the HID class driver. */
extern UsbRequests hid_requests;
extern UsbProperties hid_properties;
extern UsbLimits usb_limits;

#endif
