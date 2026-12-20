#ifndef MAIN_USB_REPORTS_H
#define MAIN_USB_REPORTS_H

#include "usb/control.h"

uint8_t *hid_get_device(uint16_t size);
uint8_t *hid_get_config(uint16_t size);
uint8_t *hid_get_string(uint16_t size);
uint8_t *hid_get_report_descriptor(uint16_t size);
uint8_t *hid_get_descriptor(uint16_t size);
/* Carries out a report from the host after its last byte has arrived. */
void hid_status_in(void);

/* Starts GET_REPORT or SET_REPORT. Returns the routine that exchanges the
 * report's bytes with the host, or NULL when the request is refused. */
UsbCopy hid_report_request(uint8_t request);

#endif
