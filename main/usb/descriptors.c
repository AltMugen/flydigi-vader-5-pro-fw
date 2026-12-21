/* Offline downloader HID interface and string descriptors. */
#include "usb/descriptors.h"
#include "usb/features.h"
#include "usb/hid.h"
#include "usb/reports.h"

const uint8_t device_descriptor[] = {
    18, 1, 0, 2, 0, 0, 0, 64, 0x83, 0x04, 0x20, 0x57, 0, 2, 1, 2, 3, 1,
};

const uint8_t config_descriptor[] = {
    9, 2, 27, 0, 1, 1, 0, 0xc0, 0, 9, 4, 0, 0, 0, 3, 0, 0, 0, 9, 0x21, 0x10, 1, 0, 1, 0x22, 103, 0,
};

#define FEATURE(id, count)                                                                         \
    0x85, id, 0x09, id, 0x15, 0, 0x26, 0xff, 0, 0x75, 8, 0x95, count, 0x85, id, 0x09, id, 0xb1, 0x82

const uint8_t hid_report_descriptor[] = {
    0x06,
    0xff,
    0,
    0x09,
    1,
    0xa1,
    1,
    FEATURE(1, POSITION_SIZE),
    FEATURE(2, CHUNK_SIZE),
    FEATURE(3, RECORD_SIZE),
    FEATURE(4, ERASE_SIZE),
    FEATURE(5, RESET_SIZE),
    0xc0,
};

const uint8_t language_descriptor[] = {4, 3, 0x09, 0x04};

const uint8_t manufacturer_descriptor[18] = {
    18, 3, 'M', 0, 'E', 0, 'G', 0, 'A', 0, 'H', 0, 'U', 0, 'N', 0, 'T', 0,
};

const uint8_t product_descriptor[44] = {
    44,  3, 'M', 0, 'H', 0, ' ', 0, 'O', 0, 'f', 0, 'f', 0, 'l', 0, 'i', 0, 'n', 0, 'e', 0,
    ' ', 0, 'D', 0, 'o', 0, 'w', 0, 'n', 0, 'l', 0, 'o', 0, 'a', 0, 'd', 0, 'e', 0, 'r', 0,
};

/* The serial number string descriptor. usb_read_serial() fills it in. */
static uint8_t usb_serial[26] = {26, 3, 'M', 0, 'H', 0, ' ', 0, ' ', 0, ' ', 0};

static void hex_string(uint32_t value, uint8_t *dest, uint8_t digits)
{
    for (uint8_t i = 0; i < digits; ++i) {
        uint8_t digit = value >> 28;
        dest[2 * i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
        dest[2 * i + 1] = 0;
        value <<= 4;
    }
}

void usb_read_serial(void)
{
    /* 96-bit unique device ID. */
    const uint32_t *uid = (const uint32_t *)0x1ffff7e8u;
    uint32_t middle = uid[1];
    uint32_t id = uid[0] + uid[2];
    if (id) {
        hex_string(id, usb_serial + 2, 8);
        hex_string(middle, usb_serial + 18, 4);
    }
}

const UsbLimits usb_limits = {1, 1};

const UsbProperties hid_properties = {
    .init = hid_init,
    .reset = hid_reset,
    .setup = hid_drop_report,
    .status_in = hid_status_in,
    .status_out = hid_status_out,
    .data_received = hid_check_report,
    .data_setup = hid_data_setup,
    .no_data_setup = hid_no_data_setup,
    .check_interface = hid_check_interface,
    .device = hid_get_device,
    .config = hid_get_config,
    .string = hid_get_string,
    .packet_size = 64,
};

const UsbRequests hid_requests = {
    .get_configuration = usb_noop,
    .set_configuration = usb_noop,
    .get_interface = usb_noop,
    .set_interface = usb_noop,
    .get_status = usb_noop,
    .clear_feature = usb_noop,
    .set_endpoint_feature = usb_noop,
    .set_device_feature = usb_noop,
    .set_address = usb_noop,
};

const UsbDescriptor hid_device = {device_descriptor, sizeof device_descriptor};
const UsbDescriptor hid_config = {config_descriptor, sizeof config_descriptor};
const UsbDescriptor hid_report = {hid_report_descriptor, sizeof hid_report_descriptor};

/* The factory string lookup accepts index 4, which aliases the HID descriptor. */
const UsbDescriptor hid_strings[5] = {
    {language_descriptor, sizeof language_descriptor},
    {manufacturer_descriptor, sizeof manufacturer_descriptor},
    {product_descriptor, sizeof product_descriptor},
    {usb_serial, sizeof usb_serial},
    {config_descriptor + 18, 9},
};
