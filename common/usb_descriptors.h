#ifndef F5_USB_DESCRIPTORS_H
#define F5_USB_DESCRIPTORS_H

#include "platform.h"

enum {
    DESC_DEVICE = 1,
    DESC_CONFIG = 2,
    DESC_STRING = 3,
    DESC_INTERFACE = 4,
    DESC_ENDPOINT = 5,
    DESC_QUALIFIER = 6,
    DESC_HID = 0x21,
    DESC_REPORT = 0x22,
};

enum { STRING_LANGUAGE, STRING_MANUFACTURER, STRING_PRODUCT, STRING_SERIAL, STRING_OS = 0xee };

enum { IF_XINPUT, IF_DESKTOP, IF_CONTROLLER, IF_VENDOR, INTERFACE_COUNT };
enum { OS_VENDOR_CODE = 0x90, OS_HEADER_SIZE = 16, OS_COMPAT_SIZE = 40 };

struct device_id {
    u8 length, type;
    u16 usb;
    u8 cls, sub, protocol, packet_size;
    u16 vid, pid, release;
    u8 vendor, product, serial, configs;
};

const u8 *get_device(void);
const u8 *get_language(void);
const u8 *interface_descriptor(u8 iface, u16 *length);
const u8 *report_descriptor(u8 iface, u16 *length);

#define DECLARE_DESCRIPTOR(name)                                                                   \
    const u8 *get_##name(void);                                                                    \
    u16 size_##name(void)

DECLARE_DESCRIPTOR(os_string);
DECLARE_DESCRIPTOR(qualifier);
DECLARE_DESCRIPTOR(os_header);
DECLARE_DESCRIPTOR(os_compat);
DECLARE_DESCRIPTOR(xinput_caps);
DECLARE_DESCRIPTOR(xinput_output_caps);
DECLARE_DESCRIPTOR(configuration);
DECLARE_DESCRIPTOR(manufacturer);
DECLARE_DESCRIPTOR(product);
DECLARE_DESCRIPTOR(serial);
#undef DECLARE_DESCRIPTOR

#endif
