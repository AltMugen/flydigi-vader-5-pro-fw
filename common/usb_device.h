#ifndef F5_USB_DEVICE_H
#define F5_USB_DEVICE_H

#include "protocol.h"
#include "usb_hid.h"

extern u8 hid_info[4];

void setup_usb(void);
void init_usb_fifo(void);
void store_callback(UsbCallback value);
void poll_usb(void);

/* Input state, USB OUT commands and interrupt reports. */
void init_input_state(void);
void handle_output(const u8 *src, u32 len);
int send_controller(const u8 *src, u8 n);
int send_xinput(const u8 *src, u8 n);

#endif
