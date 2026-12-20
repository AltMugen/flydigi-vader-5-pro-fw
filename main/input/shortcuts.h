#ifndef MAIN_SHORTCUTS_H
#define MAIN_SHORTCUTS_H

#include "inputs.h"
#include "buttons.h"

uint8_t shortcut_button(uint8_t button);
void remap_init(void);
void remap_button(uint8_t from, uint8_t to);
uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4], uint8_t valid, int elapsed);
void shortcuts_init(void);

/* What a chord asks for. The argument is the GP_ button of the two turbo
 * actions, the slot of SHORTCUT_SLOT and the direction of SHORTCUT_MODE:
 * up, left, right. */
typedef enum {
    SHORTCUT_NONE,
    SHORTCUT_FACTORY_RESET,
    SHORTCUT_CLEAR_PAIRING,
    SHORTCUT_MODE,
    SHORTCUT_CALIBRATE,
    SHORTCUT_END_CALIBRATION,
    SHORTCUT_RADIO_UPDATE,
    SHORTCUT_MAIN_UPDATE,
    SHORTCUT_POWER_OFF,
    SHORTCUT_SLOT,
    SHORTCUT_TURBO,
    SHORTCUT_EXTRA_TURBO,
    SHORTCUT_HOME,
    SHORTCUT_HOME_LONG,
    SHORTCUT_HOME_SLEEP,
    SHORTCUT_MENU_HOME,
} ShortcutAction;

typedef enum { SIMPLE_PRESS, SHORT_PRESS, LONG_PRESS } ShortcutTrigger;

typedef struct {
    uint8_t index; /* the row of the shortcut table */
    uint8_t trigger;
    uint8_t action;
    uint8_t argument;
} ShortcutEvent;

/* This module only recognises chords. It hands each one to the caller, which
 * decides what the controller does about it. */
typedef void (*ShortcutSink)(const ShortcutEvent *event);
void shortcuts_update(uint32_t elapsed, Inputs *inputs, ShortcutSink on_shortcut);
uint8_t shortcut_mode(uint8_t direction, uint8_t selector, uint8_t transport);
int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link);

#endif
