#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"

/* USB control transfers and firmware update requests. */
void store_callback(UsbCallback value);
void poll_usb(void);
void init_usb_fifo(void);
void setup_usb(void);
int read_image_crc(void);
void reset_usb_queue(void);
void usb_callback(u8 data, u32 report_id, u16 length);
void service_vendor(void);
u32 crc16(const u8 *p, int n);
u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n);

/* Radio setup and test mode. */
void radio_power(void);
void configure_timing_b0(void);
void configure_timing_a4(void);
void single_tone(u8 level, signed char channel);
void read_mode(u8 *power, u8 *channel);
u8 set_test_mode(u8 command, u8 power, u8 channel);

/* USB endpoints and report scheduling. */
int send_controller(const u8 *src, u8 n);
int send_vendor(const u8 *src, u8 n);
int send_xinput(const u8 *src, u8 n);
int send_desktop(const u8 *src, u8 n);
int send_keyboard(u8 mods, const u8 *keys);
int send_mouse(u8 buttons, int x, int y, int scroll);
int send_consumer(u8 buttons);
int send_system(u16 buttons);
int report_changed(const u8 *report, u8 n);
void desktop_timer(void);
void handle_output(const u8 *src, u32 len);
void init_input_state(void);

#endif
