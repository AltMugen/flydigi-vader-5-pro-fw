#ifndef MAIN_USB_HID_H
#define MAIN_USB_HID_H

#include "usb/control.h"

enum { GET_REPORT = 1, SET_REPORT = 9, HID_DESCRIPTOR = 0x21, REPORT_DESCRIPTOR = 0x22 };

void hid_set_configuration(void);
void hid_set_address(void);
void hid_status_out(void);
UsbResult hid_data_setup(uint8_t request);
UsbResult hid_no_data_setup(uint8_t request);
UsbResult hid_check_interface(uint8_t interface, uint8_t alternate);
void hid_init(void);
void hid_reset(void);

#endif
