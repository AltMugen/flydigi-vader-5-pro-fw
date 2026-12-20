#ifndef MAIN_USB_REPORTS_H
#define MAIN_USB_REPORTS_H

#include <stdint.h>

/* A feature report in either direction: its ID, then its bytes. */
extern uint8_t hid_report_buffer[128];
/* SET_REPORT while a report from the host waits for its status stage. */
extern uint8_t hid_pending_request;

uint8_t *hid_get_device(uint16_t size);
uint8_t *hid_get_config(uint16_t size);
uint8_t *hid_get_string(uint16_t size);
uint8_t *hid_get_report_descriptor(uint16_t size);
uint8_t *hid_get_descriptor(uint16_t size);
void hid_status_in(void);
uint8_t *hid_set_report(uint16_t size);
uint8_t *hid_get_report(uint16_t size);

#endif
