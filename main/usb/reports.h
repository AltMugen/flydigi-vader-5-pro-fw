#ifndef MAIN_USB_REPORTS_H
#define MAIN_USB_REPORTS_H

#include "usb/control.h"
#include <stdbool.h>

uint8_t *hid_get_device(uint16_t size);
uint8_t *hid_get_config(uint16_t size);
uint8_t *hid_get_string(uint16_t size);
uint8_t *hid_get_report_descriptor(uint16_t size);
uint8_t *hid_get_descriptor(uint16_t size);
/* Forgets a report from the host that has not been carried out. */
void hid_drop_report(void);
/* Whether the report that has arrived is the one that its request named. */
bool hid_check_report(void);
/* Carries out a report from the host at the end of its transfer. */
void hid_status_in(void);

/* Starts GET_REPORT or SET_REPORT. Returns the routine that exchanges the
 * report's bytes with the host, or NULL when the request is refused. */
UsbCopy hid_report_request(uint8_t request);

#endif
