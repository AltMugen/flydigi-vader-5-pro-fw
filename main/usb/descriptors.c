/* Wired HID interface and string descriptors. */
#include <stdint.h>

const uint8_t usb_state_codes[] = {0, 2, 4, 6, 7};

const uint8_t device_descriptor[] = {
    18, 1, 0, 2, 0, 0, 0, 64, 0x83, 0x04, 0x20, 0x57, 0, 2, 1, 2, 3, 1,
};

const uint8_t config_descriptor[] = {
    9, 2, 27, 0, 1, 1, 0, 0xc0, 0,
    9, 4, 0, 0, 0, 3, 0, 0, 0,
    9, 0x21, 0x10, 1, 0, 1, 0x22, 103, 0,
};

#define FEATURE(id, count) \
    0x85, id, 0x09, id, 0x15, 0, 0x26, 0xff, 0, 0x75, 8, 0x95, count, \
    0x85, id, 0x09, id, 0xb1, 0x82

const uint8_t hid_report_descriptor[] = {
    0x06, 0xff, 0, 0x09, 1, 0xa1, 1,
    FEATURE(1, 8),
    FEATURE(2, 62),
    FEATURE(3, 12),
    FEATURE(4, 4),
    FEATURE(5, 4),
    0xc0,
};

const uint8_t language_descriptor[] = {4, 3, 0x09, 0x04};

const uint8_t manufacturer_descriptor[18] = {
    18, 3, 'M', 0, 'E', 0, 'G', 0, 'A', 0, 'H', 0, 'U', 0, 'N', 0,
    'T', 0,
};

const uint8_t product_descriptor[44] = {
    44, 3, 'M', 0, 'H', 0, ' ', 0, 'O', 0, 'f', 0, 'f', 0, 'l', 0,
    'i', 0, 'n', 0, 'e', 0, ' ', 0, 'D', 0, 'o', 0, 'w', 0, 'n', 0, 'l', 0,
    'o', 0, 'a', 0, 'd', 0, 'e', 0, 'r', 0,
};
