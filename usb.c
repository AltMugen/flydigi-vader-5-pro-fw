/* USB descriptors and the fixed replies to XInput capability requests. */
#include "platform.h"

#define LOHI(n)                  ((n) & 255), (((n) >> 8) & 255)
#define IFACE(i, n, cl, sub, pr) 9, 4, i, 0, n, cl, sub, pr, 0
#define HID(n)                   9, 0x21, LOHI(0x111), 0, 1, 0x22, LOHI(n)
#define EP(a, n, t)              7, 5, a, 3, LOHI(n), t
#define STRING(s)                {sizeof(L##s), 3, L##s}

struct string_slot {
    u8 length, kind;
    u16 chars[41];
};

struct device_id {
    u8 length, type;
    u16 usb;
    u8 cls, sub, protocol, packet_size;
    u16 vid, pid, release;
    u8 vendor, product, serial, configs;
};

/* The device descriptor and its three strings live in RAM. */
static struct string_slot manufacturer_str = STRING("Flydigi");
static struct device_id usb_device_desc = {18,     1,      0x0200, 0, 0, 0, 8,
                                           0x37d7, 0x2401, 1,      0, 2, 3, 1};
static struct string_slot product_str = STRING("Flydigi Vader 5 Pro");
static struct string_slot serial_str = STRING("Flydigi Vader 5 Pro");

static const u8 configuration_desc[] = {9,
                                        2,
                                        LOHI(131),
                                        4,
                                        1,
                                        0,
                                        0x80,
                                        250,
                                        IFACE(0, 2, 0xff, 0x5d, 1),
                                        17,
                                        0x21,
                                        0x10,
                                        1,
                                        1,
                                        0x25,
                                        0x81,
                                        20,
                                        3,
                                        3,
                                        3,
                                        4,
                                        0x13,
                                        5,
                                        8,
                                        3,
                                        3,
                                        EP(0x81, 32, 1),
                                        EP(5, 32, 1),
                                        IFACE(1, 1, 3, 0, 0),
                                        HID(199),
                                        EP(0x82, 64, 1),
                                        IFACE(2, 2, 3, 0, 0),
                                        HID(34),
                                        EP(0x83, 64, 1),
                                        EP(6, 64, 2),
                                        IFACE(3, 1, 3, 0, 0),
                                        HID(31),
                                        EP(0x84, 64, 1)};
static const u8 language_desc[] = {4, 3, LOHI(0x409)};

static const struct {
    u8 length, type;
    u16 name[7];
    u8 code, pad;
} os_string_descriptor = {18, 3, {'M', 'S', 'F', 'T', '1', '0', '0'}, 0x90, 0};

struct compat_id {
    u32 size;
    u16 version, index;
    u8 n, reserved[7];
};
static const struct compat_id ms_feature_header = {40, 0x100, 4, 1, {0}};

#define PAGE(x)      0x05, x
#define VENDOR(x)    0x06, LOHI(x)
#define USE(x)       0x09, x
#define APPLICATION  0xa1, 1
#define PHYSICAL     0xa1, 0
#define END          0xc0
#define ID(n)        0x85, n
#define USAGES(x, y) 0x19, x, 0x29, y
#define BOUNDS(x, y) 0x15, x, 0x25, y
#define BYTE_LIMITS  0x15, 0, 0x26, 255, 0
#define BITS(n)      0x75, n
#define COUNT(n)     0x95, n
#define IN(x)        0x81, x
#define OUT(x)       0x91, x
#define FEATURE(x)   0xb1, x
static const u8 controller_hid[] = {VENDOR(0xffa0), USE(1),    APPLICATION, USE(3), BYTE_LIMITS,
                                    BITS(8),        COUNT(32), IN(2),       USE(5), BYTE_LIMITS,
                                    BITS(8),        COUNT(32), OUT(2),      END};
static const u8 device_qualifier[] = {10, 6, LOHI(0x200), 0xff, 0, 0xff, 64, 1, 0};
static const u8 desktop_hid[] = {
    /* Keyboard */
    PAGE(1), USE(6), APPLICATION, ID(1), PAGE(7), USAGES(0xe0, 0xe7), BOUNDS(0, 1), BITS(1),
    COUNT(8), IN(2), COUNT(1), BITS(8), IN(3), COUNT(6), BITS(8), BOUNDS(0, 101), PAGE(7),
    USAGES(0, 101), IN(0), END,
    /* Mouse with five buttons, X, Y and wheel */
    PAGE(1), USE(2), APPLICATION, ID(3), USE(1), PHYSICAL, PAGE(9), USAGES(1, 5), BOUNDS(0, 1),
    COUNT(5), BITS(1), IN(2), COUNT(1), BITS(3), IN(1), PAGE(1), USE(0x30), USE(0x31),
    BOUNDS(0x81, 127), BITS(8), COUNT(2), IN(6), USE(0x38), BOUNDS(0x81, 127), BITS(8), COUNT(1),
    IN(6), END, END,
    /* Consumer control */
    PAGE(12), USE(1), APPLICATION, ID(4), USE(0xe9), USE(0xea), USE(0xcd), USE(0xb5), USE(0xb6),
    USE(0xb7), USE(0xb8), USE(0xe2), BOUNDS(0, 1), BITS(1), COUNT(8), IN(2), COUNT(8), IN(3), END,
    /* System control */
    PAGE(1), USE(0x80), APPLICATION, ID(5), USE(0x81), USE(0x82), USE(0x83), USE(0x84), USE(0x85),
    USE(0x86), USE(0x87), USE(0x88), USE(0x89), USE(0x8a), USE(0x8b), USE(0x8c), USE(0x8d),
    BOUNDS(0, 1), BITS(1), COUNT(14), IN(2), COUNT(2), IN(3), END};
static const u8 vendor_control_hid[] = {VENDOR(0xffef), USE(0),  APPLICATION, ID(5), BYTE_LIMITS,
                                        COUNT(63),      BITS(8), USE(1),      IN(2), USE(2),
                                        OUT(2),         USE(3),  FEATURE(2),  END};

static const struct {
    struct compat_id header;
    u8 interface, reserved;
    char driver[8], sub[8];
    u8 pad[6];
} ms_compatible_id_descriptor = {{40, 0x100, 4, 1, {0}}, 0, 4, "XUSB10", {0}, {0}};

typedef char sizes[(sizeof(controller_hid) == 34 && sizeof(desktop_hid) == 199 &&
                    sizeof(vendor_control_hid) == 31 && sizeof(configuration_desc) == 131 &&
                    sizeof(struct string_slot) == 84 && sizeof(struct device_id) == 18)
                       ? 1
                       : -1];

/* Request 1 on the XInput interface returns either 8 or 20 bytes. */
static const u8 xinput_data_short[] = {0, 8, 0, 0xff, 0xff, 0, 0, 0};
static const u8 xinput_data_full[] = {
    0, 20, 0xff, 0xf7, 0xff, 0xff, LOHI(0xffc0), LOHI(0xffc0), LOHI(0xffc0), LOHI(0xffc0),
    0, 0,  0,    0,    0,    0};

#define DESC(name, field)                                                                          \
    const u8 *get_##name(void)                                                                     \
    {                                                                                              \
        return (const u8 *)&field;                                                                 \
    }
#define LEN(field, n)                                                                              \
    u16 size_##field(void)                                                                         \
    {                                                                                              \
        return n;                                                                                  \
    }
#define FIXED_DESC(name, field)                                                                    \
    DESC(name, field)                                                                              \
    LEN(name, sizeof(field))

#define STRING_DESC(name, field)                                                                   \
    DESC(name, field)                                                                              \
    LEN(name, field.length)

FIXED_DESC(os_string, os_string_descriptor)
FIXED_DESC(qualifier, device_qualifier)
FIXED_DESC(os_header, ms_feature_header)
FIXED_DESC(os_compat, ms_compatible_id_descriptor)
FIXED_DESC(xinput_caps, xinput_data_full)
FIXED_DESC(xinput_zero, xinput_data_short)
DESC(device, usb_device_desc)
FIXED_DESC(configuration, configuration_desc)

const u8 *report_descriptor(u8 iface, u16 *n)
{
    if (iface == 0) {
        *n = 0;
        return language_desc;
    }
    if (iface == 1) {
        *n = sizeof(desktop_hid);
        return desktop_hid;
    }
    if (iface == 2) {
        *n = sizeof(controller_hid);
        return controller_hid;
    }
    *n = sizeof(vendor_control_hid);
    return vendor_control_hid;
}

const u8 *interface_descriptor(u8 iface, u16 *n)
{
    if (iface == 0) {
        *n = 31;
        return configuration_desc + 18;
    } else if (iface == 1) {
        *n = 16;
        return configuration_desc + 58;
    } else if (iface == 2) {
        *n = 23;
        return configuration_desc + 83;
    } else {
        *n = 16;
        return configuration_desc + 115;
    }
}

DESC(language, language_desc)
STRING_DESC(manufacturer, manufacturer_str)
STRING_DESC(serial, serial_str)
STRING_DESC(product, product_str)
