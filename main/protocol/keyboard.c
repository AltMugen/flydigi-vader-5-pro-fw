/* HID press/release sequence for https://space_station.flydigi.com/ */
#include "protocol/keyboard.h"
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

static const KeyStroke website_keys[] = {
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
    bool active;
    uint16_t index, delay;
    uint32_t last;
    KeyboardMouse current;
} shortcut;

void start_website_shortcut(void)
{
    shortcut.active = true;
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

bool website_shortcut(KeyboardMouse *out)
{
    if (!out || !shortcut.active)
        return false;
    uint32_t now = ticks();
    if (now - shortcut.last > 500) {
        shortcut.active = false;
        shortcut.index = 0;
        shortcut.delay = 0;
        memset(&shortcut.current, 0, sizeof(shortcut.current));
        set_key(out, 0, 0);
        return true;
    }
    shortcut.last = now;
    if (shortcut.delay < hold_time(shortcut.index)) {
        shortcut.delay++;
        *out = shortcut.current;
        return true;
    }
    shortcut.delay = 0;
    if (shortcut.index >= sizeof(website_keys) / sizeof(website_keys[0])) {
        shortcut.active = false;
        memset(&shortcut.current, 0, sizeof(shortcut.current));
        set_key(out, 0, 0);
        return true;
    }
    KeyStroke key = website_keys[shortcut.index];
    set_key(&shortcut.current, key.modifiers, key.usage);
    *out = shortcut.current;
    shortcut.index++;
    return true;
}

static struct {
    KeyboardMouse current;  /* the state of the last pass, from save_keyboard() */
    KeyboardMouse injected; /* waits for take_keyboard() while pending is set */
    bool pending;
    /* Nothing in this firmware writes these three, so the keyboard snapshot
     * reports them as zero. */
    KeyboardMouse sent;
    uint8_t status;
    uint8_t sequence;
} keyboard;

/* A KeyboardMouse as the keyboard snapshot lays it out, with the mouse
 * movement cut to a byte and without the wheel. */
typedef struct __attribute__((packed)) {
    uint8_t flags, consumer_keys, system_bytes[2], mouse_buttons;
    int8_t dx, dy;
    uint8_t modifiers, keys[3];
} KeyboardState;

typedef struct __attribute__((packed)) {
    uint8_t sequence;
    KeyboardState current, sent;
    uint8_t status; /* keyboard.status, and INJECTION_PENDING */
} KeyboardSnapshot;
_Static_assert(sizeof(KeyboardSnapshot) == 24, "KeyboardSnapshot size");

enum { INJECTION_PENDING = 0x80 };

void save_keyboard(const KeyboardMouse *state)
{
    if (state)
        keyboard.current = *state;
}

void inject_keyboard(const KeyboardMouse *state)
{
    if (!state)
        return;
    keyboard.injected = *state;
    keyboard.injected.flags &= GROUP_DESKTOP;
    keyboard.pending = true;
}

bool take_keyboard(KeyboardMouse *state)
{
    if (!state || !keyboard.pending)
        return false;
    *state = keyboard.injected;
    keyboard.pending = false;
    return true;
}

static KeyboardState keyboard_state(const KeyboardMouse *k)
{
    return (KeyboardState){
        .flags = k->flags,
        .consumer_keys = k->consumer_keys,
        .system_bytes = {k->system_bytes[0], k->system_bytes[1]},
        .mouse_buttons = k->mouse_buttons,
        .dx = mouse_delta(k->dx),
        .dy = mouse_delta(k->dy),
        .modifiers = k->modifiers,
        .keys = {k->keys[0], k->keys[1], k->keys[2]},
    };
}

uint8_t keyboard_report(uint8_t *out, uint8_t capacity)
{
    KeyboardSnapshot s = {
        .sequence = keyboard.sequence,
        .current = keyboard_state(&keyboard.current),
        .sent = keyboard_state(&keyboard.sent),
        .status = keyboard.status | (keyboard.pending ? INJECTION_PENDING : 0),
    };
    if (!out || capacity < sizeof s)
        return 0;
    memcpy(out, &s, sizeof s);
    return sizeof s;
}
