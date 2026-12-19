#ifndef MAIN_SHORTCUTS_H
#define MAIN_SHORTCUTS_H

#include "inputs.h"
#include "buttons.h"

uint8_t shortcut_button(uint8_t button);
void remap_init(void);
void remap_button(uint8_t from, uint8_t to);
uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4],
                     uint8_t valid, int elapsed);
void shortcuts_init(void);
uint8_t shortcut_mode(uint8_t direction, uint8_t selector, uint8_t transport);
int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link);

#endif
