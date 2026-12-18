#include <stdint.h>

const uint8_t button_to_shortcut[24] = {
    4, 5, 7, 8, 10, 11, 6, 9, 14, 15, 0, 2,
    3, 1, 0, 0, 16, 17, 18, 19, 20, 21, 22, 23,
};

const uint8_t shortcut_to_button[24] = {
    10, 13, 11, 12, 0, 1, 6, 2, 3, 7, 4, 5,
    255, 255, 8, 9, 14, 15, 16, 17, 18, 19, 20, 21,
};
