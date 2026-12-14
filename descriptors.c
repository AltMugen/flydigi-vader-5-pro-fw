/* USB control transfers use descriptor addresses, sizes and RAM string slots. */
#include "platform.h"

extern const u8 os_string[], qualifier[], os_header[], os_compat[], xinput_caps[], xinput_zero[];
extern const u8 device[], configuration[], language[], desktop_hid[], private_hid[], vendor_hid[];
extern u8 manufacturer[], serial[], product[];

#define DESC(field)                                                                                \
    FN(get_##field)                                                                                \
    const u8 *get_##field(void)                                                                    \
    {                                                                                              \
        return field;                                                                              \
    }
#define LEN(field, n)                                                                              \
    FN(size_##field)                                                                               \
    u16 size_##field(void)                                                                         \
    {                                                                                              \
        return n;                                                                                  \
    }
DESC(os_string)
LEN(os_string, 18)
DESC(qualifier)
LEN(qualifier, 10)
DESC(os_header)
LEN(os_header, 16)
DESC(os_compat)
LEN(os_compat, 40)
DESC(xinput_caps)
LEN(xinput_caps, 20)
DESC(xinput_zero)
LEN(xinput_zero, 8)
DESC(device)
DESC(configuration)
LEN(configuration, 131)

FN(report_descriptor)
const u8 *report_descriptor(u8 iface, u16 *n)
{
    if (iface == 0) {
        *n = 0;
        return language;
    }
    if (iface == 1) {
        *n = 199;
        return desktop_hid;
    }
    if (iface == 2) {
        *n = 34;
        return private_hid;
    }
    *n = 31;
    return vendor_hid;
}

FN(interface_descriptor)
const u8 *interface_descriptor(u8 iface, u16 *n)
{
    if (iface == 0) {
        *n = 31;
        return (const u8 *)((u32)configuration + 18);
    } else if (iface == 1) {
        *n = 16;
        return (const u8 *)((u32)configuration + 58);
    } else if (iface == 2) {
        *n = 23;
        return (const u8 *)((u32)configuration + 83);
    } else {
        *n = 16;
        return (const u8 *)((u32)configuration + 115);
    }
}
DESC(language)
DESC(manufacturer)
LEN(manufacturer, manufacturer[0])
DESC(serial)
LEN(serial, serial[0])
DESC(product)
LEN(product, product[0])
