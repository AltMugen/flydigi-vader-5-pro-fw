/* HID press/release sequence for https://space_station.flydigi.com/ */
#include "keyboard.h"
#include "driver/delay.h"
#include <string.h>

typedef struct {
    uint8_t modifiers;
    uint8_t usage;
} KeyStroke;

enum {
    SHIFT = 2,
    WIN = 8,
    KEY_A = 4,
    KEY_ENTER = 40,
    KEY_ESC = 41,
    KEY_MINUS = 45,
    KEY_SEMICOLON = 51,
    KEY_DOT = 55,
    KEY_SLASH = 56,
    KEY_CAPS = 57
};

#define LETTER(c)  {0, KEY_A + ((c) - 'a')}, {0, 0}
#define RUN_DIALOG {WIN, 0}, {WIN, KEY_A + ('r' - 'a')}, {WIN, 0}, {0, 0}

const KeyStroke website_keys[] = {
    RUN_DIALOG,
    {0, KEY_CAPS},
    {0, 0},
    {0, KEY_ESC},
    {0, 0},
    RUN_DIALOG,
    LETTER('h'),
    LETTER('t'),
    LETTER('t'),
    LETTER('p'),
    LETTER('s'),
    {SHIFT, KEY_SEMICOLON},
    {0, 0},
    {0, KEY_SLASH},
    {0, 0},
    {0, KEY_SLASH},
    {0, 0},
    LETTER('s'),
    LETTER('p'),
    LETTER('a'),
    LETTER('c'),
    LETTER('e'),
    {SHIFT, KEY_MINUS},
    {0, 0},
    LETTER('s'),
    LETTER('t'),
    LETTER('a'),
    LETTER('t'),
    LETTER('i'),
    LETTER('o'),
    LETTER('n'),
    {0, KEY_DOT},
    {0, 0},
    LETTER('f'),
    LETTER('l'),
    LETTER('y'),
    LETTER('d'),
    LETTER('i'),
    LETTER('g'),
    LETTER('i'),
    {0, KEY_DOT},
    {0, 0},
    LETTER('c'),
    LETTER('o'),
    LETTER('m'),
    {0, KEY_SLASH},
    {0, 0},
    {0, KEY_CAPS},
    {0, 0},
    {0, KEY_ENTER},
    {0, 0},
};

static struct {
    uint8_t active;
    uint16_t index, delay;
    uint32_t last;
    KeyboardMouse current;
} shortcut;

void start_website_shortcut(void)
{
    shortcut.active = 1;
    shortcut.index = 0;
    shortcut.delay = 0;
    shortcut.last = ticks();
    memset(&shortcut.current, 0, sizeof(shortcut.current));
}

static uint16_t hold_time(uint16_t index)
{
    switch (index) {
        case 6:
            return 100;
        case 8:
            return 80;
        case 12:
            return 200;
        case 82:
            return 150;
        case 83:
            return 20;
        default:
            return 5;
    }
}

static void set_key(KeyboardMouse *out, uint8_t modifiers, uint8_t usage)
{
    memset(out, 0, sizeof(*out));
    out->flags = KEYBOARD;
    out->modifiers = modifiers;
    out->keys[0] = usage;
}

int website_shortcut(KeyboardMouse *out)
{
    if (!out || !shortcut.active)
        return 0;
    uint32_t now = ticks();
    if (now - shortcut.last > 500) {
        shortcut.active = 0;
        shortcut.index = 0;
        shortcut.delay = 0;
        memset(&shortcut.current, 0, sizeof(shortcut.current));
        set_key(out, 0, 0);
        return 1;
    }
    shortcut.last = now;
    if (shortcut.delay < hold_time(shortcut.index)) {
        shortcut.delay++;
        *out = shortcut.current;
        return 1;
    }
    shortcut.delay = 0;
    if (shortcut.index >= sizeof(website_keys) / sizeof(website_keys[0])) {
        shortcut.active = 0;
        memset(&shortcut.current, 0, sizeof(shortcut.current));
        set_key(out, 0, 0);
        return 1;
    }
    KeyStroke key = website_keys[shortcut.index];
    set_key(&shortcut.current, key.modifiers, key.usage);
    *out = shortcut.current;
    shortcut.index++;
    return 1;
}
