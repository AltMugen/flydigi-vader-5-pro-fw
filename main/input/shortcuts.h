#ifndef MAIN_SHORTCUTS_H
#define MAIN_SHORTCUTS_H

#include "inputs.h"
#include "buttons.h"

typedef struct {
    uint8_t buttons[3];
    uint8_t count;
    uint32_t min_ms, max_ms;
    enum { SIMPLE_PRESS, SHORT_PRESS, LONG_PRESS } trigger;
    void (*action)(void);
} Shortcut;

enum { SHORTCUT_COUNT = 41 };
extern const Shortcut shortcuts[SHORTCUT_COUNT];

uint8_t shortcut_button(uint8_t button);
void remap_init(void);
uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4],
                     uint8_t valid, int elapsed);
void shortcuts_init(void);
uint8_t shortcut_mode(uint8_t direction, uint8_t selector, uint8_t transport);
int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link);

#endif
