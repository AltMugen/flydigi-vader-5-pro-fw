#ifndef F5_USB_HID_H
#define F5_USB_HID_H
#include "platform.h"

int send_desktop(const u8 *src, u8 n);
int send_vendor(const u8 *src, u8 n);
int send_keyboard(u8 mods, const u8 *keys);
int send_mouse(u8 buttons, int x, int y, int scroll);
int send_consumer(u8 buttons);
int send_system(u16 buttons);

#endif
