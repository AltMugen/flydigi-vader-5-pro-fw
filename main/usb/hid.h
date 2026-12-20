#ifndef MAIN_USB_HID_H
#define MAIN_USB_HID_H

#include "usb/control.h"

extern const uint8_t device_descriptor[18], config_descriptor[27], hid_report_descriptor[103];
extern const uint8_t manufacturer_descriptor[18], product_descriptor[44], language_descriptor[4];
extern const uint8_t hid_set_report_index[5];
extern const uint8_t hid_report_sizes[5];
extern uint8_t usb_serial[26];

enum { GET_REPORT = 1, SET_REPORT = 9, HID_DESCRIPTOR = 0x21, REPORT_DESCRIPTOR = 0x22 };
extern uint8_t hid_report_buffer[128];
extern uint8_t hid_pending_request;

typedef uint8_t (*HidFeature)(uint8_t *data);
extern HidFeature hid_features[8];
extern UsbDescriptor hid_strings[5], hid_report, hid_config, hid_device;

void hid_set_configuration(void);
void hid_set_address(void);
void hid_status_out(void);
UsbResult hid_data_setup(uint8_t request);
UsbResult hid_no_data_setup(uint8_t request);
UsbResult hid_check_interface(uint8_t interface, uint8_t alternate);
void hid_init(void);
void hid_reset(void);
uint8_t *hid_get_device(uint16_t size);
uint8_t *hid_get_config(uint16_t size);
uint8_t *hid_get_string(uint16_t size);
uint8_t *hid_get_report_descriptor(uint16_t size);
uint8_t *hid_get_descriptor(uint16_t size);
void hid_status_in(void);
uint8_t *hid_set_report(uint16_t size);
uint8_t *hid_get_report(uint16_t size);

#endif
