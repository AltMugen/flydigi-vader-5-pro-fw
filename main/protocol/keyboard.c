/* HID press/release sequence for https://space_station.flydigi.com/ */
#include <stdint.h>

typedef struct {
    uint8_t modifiers;
    uint8_t usage;
} KeyStroke;

enum {
    SHIFT = 2, WIN = 8, KEY_A = 4, KEY_ENTER = 40, KEY_ESC = 41,
    KEY_MINUS = 45, KEY_SEMICOLON = 51, KEY_DOT = 55, KEY_SLASH = 56, KEY_CAPS = 57
};

#define LETTER(c) {0, KEY_A + ((c) - 'a')}, {0, 0}
#define RUN_DIALOG {WIN, 0}, {WIN, KEY_A + ('r' - 'a')}, {WIN, 0}, {0, 0}

const KeyStroke website_keys[] = {
    RUN_DIALOG,
    {0, KEY_CAPS}, {0, 0}, {0, KEY_ESC}, {0, 0},
    RUN_DIALOG,
    LETTER('h'), LETTER('t'), LETTER('t'), LETTER('p'), LETTER('s'),
    {SHIFT, KEY_SEMICOLON}, {0, 0}, {0, KEY_SLASH}, {0, 0}, {0, KEY_SLASH}, {0, 0},
    LETTER('s'), LETTER('p'), LETTER('a'), LETTER('c'), LETTER('e'),
    {SHIFT, KEY_MINUS}, {0, 0},
    LETTER('s'), LETTER('t'), LETTER('a'), LETTER('t'), LETTER('i'), LETTER('o'), LETTER('n'),
    {0, KEY_DOT}, {0, 0},
    LETTER('f'), LETTER('l'), LETTER('y'), LETTER('d'), LETTER('i'), LETTER('g'), LETTER('i'),
    {0, KEY_DOT}, {0, 0},
    LETTER('c'), LETTER('o'), LETTER('m'), {0, KEY_SLASH}, {0, 0},
    {0, KEY_CAPS}, {0, 0}, {0, KEY_ENTER}, {0, 0},
};
