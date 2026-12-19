/* USB descriptors and the fixed replies to XInput capability requests. */
#include "usb_descriptors.h"
#include "usb_config.h"

#define LOHI(n)                  ((n) & 255), (((n) >> 8) & 255)
#define IFACE(i, n, cl, sub, pr) 9, DESC_INTERFACE, i, 0, n, cl, sub, pr, 0
#define HID(n)                   9, DESC_HID, LOHI(0x111), 0, 1, DESC_REPORT, LOHI(n)
#define EP(a, n, t)              7, DESC_ENDPOINT, a, 3, LOHI(n), t
#define STRING(s)                {sizeof(L##s), DESC_STRING, L##s}

struct string_slot {
    u8 length, kind;
    u16 chars[41];
};

/* The device descriptor and its three strings live in RAM. */
static struct string_slot manufacturer_str = STRING("Flydigi");
static struct device_id usb_device_desc = {
    .length = sizeof(struct device_id),
    .type = DESC_DEVICE,
    .usb = 0x0200,
    .packet_size = EP_CONTROL_SIZE,
    .vid = 0x37d7,
    .pid = 0x2401,
    .release = 1,
    .product = STRING_PRODUCT,
    .serial = STRING_SERIAL,
    .configs = 1,
};
/* The firmware supplies the same text for both USB string indices. */
static struct string_slot serial_number = STRING("Flydigi Vader 5 Pro");
static struct string_slot product_name = STRING("Flydigi Vader 5 Pro");

static const u8 language_desc[] = {4, DESC_STRING, LOHI(0x409)};

static const struct {
    u8 length, type;
    u16 name[7];
    u8 code, pad;
} os_string_descriptor = {18, DESC_STRING, {'M', 'S', 'F', 'T', '1', '0', '0'}, OS_VENDOR_CODE, 0};

struct compat_id {
    u32 size;
    u16 version, index;
    u8 n, reserved[7];
};

#define COMPAT_HEADER {OS_COMPAT_SIZE, 0x100, 4, 1, {0}}
static const struct compat_id ms_feature_header = COMPAT_HEADER;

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
static const u8 controller_hid[] = {
    VENDOR(0xffa0), USE(1), APPLICATION, USE(3),  BYTE_LIMITS,        BITS(8), COUNT(REPORT_SIZE),
    IN(2),          USE(5), BYTE_LIMITS, BITS(8), COUNT(REPORT_SIZE), OUT(2),  END};
static const u8 device_qualifier[] = {10, DESC_QUALIFIER, LOHI(0x200), 0xff, 0, 0xff, 64, 1, 0};
static const u8 desktop_hid[] = {
    /* Keyboard */
    PAGE(1), USE(6), APPLICATION, ID(KEYBOARD_ID), PAGE(7), USAGES(0xe0, 0xe7), BOUNDS(0, 1),
    BITS(1), COUNT(8), IN(2), COUNT(1), BITS(8), IN(3), COUNT(USB_KEY_COUNT), BITS(8),
    BOUNDS(0, 101), PAGE(7), USAGES(0, 101), IN(0), END,
    /* Mouse with five buttons, X, Y and wheel */
    PAGE(1), USE(2), APPLICATION, ID(MOUSE_ID), USE(1), PHYSICAL, PAGE(9), USAGES(1, 5),
    BOUNDS(0, 1), COUNT(5), BITS(1), IN(2), COUNT(1), BITS(3), IN(1), PAGE(1), USE(0x30), USE(0x31),
    BOUNDS(0x81, 127), BITS(8), COUNT(2), IN(6), USE(0x38), BOUNDS(0x81, 127), BITS(8), COUNT(1),
    IN(6), END, END,
    /* Consumer control */
    PAGE(12), USE(1), APPLICATION, ID(CONSUMER_ID), USE(0xe9), USE(0xea), USE(0xcd), USE(0xb5),
    USE(0xb6), USE(0xb7), USE(0xb8), USE(0xe2), BOUNDS(0, 1), BITS(1), COUNT(8), IN(2), COUNT(8),
    IN(3), END,
    /* System control */
    PAGE(1), USE(0x80), APPLICATION, ID(SYSTEM_ID), USE(0x81), USE(0x82), USE(0x83), USE(0x84),
    USE(0x85), USE(0x86), USE(0x87), USE(0x88), USE(0x89), USE(0x8a), USE(0x8b), USE(0x8c),
    USE(0x8d), BOUNDS(0, 1), BITS(1), COUNT(14), IN(2), COUNT(2), IN(3), END};
static const u8 vendor_control_hid[] = {VENDOR(VENDOR_USAGE_PAGE),
                                        USE(0),
                                        APPLICATION,
                                        ID(VENDOR_REPORT_ID),
                                        BYTE_LIMITS,
                                        COUNT(VENDOR_SIZE - 1),
                                        BITS(8),
                                        USE(1),
                                        IN(2),
                                        USE(2),
                                        OUT(2),
                                        USE(3),
                                        FEATURE(2),
                                        END};

static const struct {
    struct compat_id header;
    u8 interface, reserved;
    char driver[8], sub[8];
    u8 pad[6];
} ms_compatible_id_descriptor = {COMPAT_HEADER, IF_XINPUT, 4, "XUSB10", {0}, {0}};

STATIC_ASSERT(os_header_size, sizeof ms_feature_header == OS_HEADER_SIZE);
STATIC_ASSERT(os_compat_size, sizeof ms_compatible_id_descriptor == OS_COMPAT_SIZE);

/* Each interface request starts after the interface header and includes its endpoints. */
struct configuration {
    u8 header[9];
    u8 xinput_iface[9], xinput[17 + 2 * 7];
    u8 desktop_iface[9], desktop[9 + 7];
    u8 controller_iface[9], controller[9 + 2 * 7];
    u8 vendor_iface[9], vendor[9 + 7];
};

static const struct configuration configuration_desc = {
    .header = {9, DESC_CONFIG, LOHI(sizeof(struct configuration)), INTERFACE_COUNT, 1, 0, 0x80,
               250},
    .xinput_iface = {IFACE(IF_XINPUT, 2, 0xff, 0x5d, 1)},
    .xinput = {17, 0x21, 0x10, 1, 1, 0x25, 0x80 | EP_XINPUT, XINPUT_SIZE, 3, 3, 3, 4, 0x13,
               EP_XINPUT_OUT, XINPUT_OUTPUT_SIZE, 3, 3, EP(0x80 | EP_XINPUT, REPORT_SIZE, 1),
               EP(EP_XINPUT_OUT, REPORT_SIZE, 1)},
    .desktop_iface = {IFACE(IF_DESKTOP, 1, 3, 0, 0)},
    .desktop = {HID(sizeof desktop_hid), EP(0x80 | EP_DESKTOP, 64, 1)},
    .controller_iface = {IFACE(IF_CONTROLLER, 2, 3, 0, 0)},
    .controller = {HID(sizeof controller_hid), EP(0x80 | EP_CONTROLLER, 64, 1),
                   EP(EP_CONTROLLER_OUT, 64, 2)},
    .vendor_iface = {IFACE(IF_VENDOR, 1, 3, 0, 0)},
    .vendor = {HID(sizeof vendor_control_hid), EP(0x80 | EP_VENDOR, VENDOR_SIZE, 1)},
};

STATIC_ASSERT(controller_hid_size, sizeof(controller_hid) == 34);
STATIC_ASSERT(desktop_hid_size, sizeof(desktop_hid) == 199);
STATIC_ASSERT(vendor_hid_size, sizeof(vendor_control_hid) == 31);
STATIC_ASSERT(config_size, sizeof(configuration_desc) == 131);
STATIC_ASSERT(string_slot_size, sizeof(struct string_slot) == 84);
STATIC_ASSERT(device_size, sizeof(struct device_id) == 18);

/* Request 1 on the XInput interface returns either 8 or 20 bytes. */
static const u8 xinput_data_short[] = {0, XINPUT_OUTPUT_SIZE, 0, 0xff, 0xff, 0, 0, 0};
static const u8 xinput_data_full[] = {
    0, XINPUT_SIZE, 0xff, 0xf7, 0xff, 0xff, LOHI(0xffc0), LOHI(0xffc0), LOHI(0xffc0), LOHI(0xffc0),
    0, 0,           0,    0,    0,    0};

STATIC_ASSERT(input_caps_size, sizeof xinput_data_full == XINPUT_SIZE);
STATIC_ASSERT(output_caps_size, sizeof xinput_data_short == XINPUT_OUTPUT_SIZE);

#define DESC(name, field)                                                                          \
    const u8 *get_##name(void)                                                                     \
    {                                                                                              \
        return (const u8 *)&(field);                                                               \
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
    LEN(name, (field).length)

FIXED_DESC(os_string, os_string_descriptor)
FIXED_DESC(qualifier, device_qualifier)
FIXED_DESC(os_header, ms_feature_header)
FIXED_DESC(os_compat, ms_compatible_id_descriptor)
FIXED_DESC(xinput_caps, xinput_data_full)
FIXED_DESC(xinput_output_caps, xinput_data_short)
DESC(device, usb_device_desc)
FIXED_DESC(configuration, configuration_desc)

const u8 *report_descriptor(u8 iface, u16 *n)
{
    if (iface == IF_XINPUT) {
        *n = 0;
        return language_desc;
    }
    if (iface == IF_DESKTOP) {
        *n = sizeof(desktop_hid);
        return desktop_hid;
    }
    if (iface == IF_CONTROLLER) {
        *n = sizeof(controller_hid);
        return controller_hid;
    }
    *n = sizeof(vendor_control_hid);
    return vendor_control_hid;
}

const u8 *interface_descriptor(u8 iface, u16 *n)
{
    if (iface == IF_XINPUT) {
        *n = sizeof configuration_desc.xinput;
        return configuration_desc.xinput;
    }
    if (iface == IF_DESKTOP) {
        *n = sizeof configuration_desc.desktop;
        return configuration_desc.desktop;
    }
    if (iface == IF_CONTROLLER) {
        *n = sizeof configuration_desc.controller;
        return configuration_desc.controller;
    }
    *n = sizeof configuration_desc.vendor;
    return configuration_desc.vendor;
}

DESC(language, language_desc)
STRING_DESC(manufacturer, manufacturer_str)
STRING_DESC(product, product_name)
STRING_DESC(serial, serial_number)
