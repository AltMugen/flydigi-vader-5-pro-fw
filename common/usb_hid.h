#ifndef F5_USB_HID_H
#define F5_USB_HID_H
#include "desktop.h"

int send_desktop(const u8 *src, u8 n);
int send_vendor(const u8 *src, u8 n);
int send_keyboard(u8 mods, const u8 *keys);
int send_mouse(u8 buttons, int x, int y, int scroll);
int send_consumer(u8 buttons);
int send_system(u16 buttons);

/* Send one pending report on EP2. Keep the wheel delta while EP2 is busy. */
static inline int send_hid_slot(u8 index)
{
    switch (index) {
        case SLOT_KEYBOARD: {
            u8 keys[USB_KEY_COUNT] = {0};
            for (size_t key = 0; key < sizeof desktop_input.key; key++)
                keys[key] = desktop_input.key[key];
            return send_keyboard(desktop_input.mods, keys);
        }
        case SLOT_CONSUMER:
            return send_consumer(desktop_input.consumer);
        case SLOT_SYSTEM:
            return send_system(desktop_input.system.bits);
        case SLOT_MOUSE:
            if (!send_mouse(desktop_input.mouse, desktop_input.dx, desktop_input.dy, wheel))
                return 0;
            wheel = 0;
            return 1;
        default:
            return 0;
    }
}

#endif
