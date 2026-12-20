#ifndef MAIN_SHORTCUTS_H
#define MAIN_SHORTCUTS_H

#include "base/buttons.h"
#include "base/frame.h"
#include "input/remap.h"
#include <stdbool.h>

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

/* When a chord fires: a tap on release, a hold once its time is up.
 * TRIGGER_SIMPLE fires like a hold; no shortcut has it. It is kept from the
 * factory image, unused. */
typedef enum { TRIGGER_SIMPLE, TRIGGER_TAP, TRIGGER_HOLD } ShortcutTrigger;

typedef struct {
    uint8_t index; /* the row of the shortcut table */
    ShortcutTrigger trigger;
    ShortcutAction action;
    uint8_t argument; /* see ShortcutAction */
} ShortcutEvent;

/* This module only recognises chords and remapping gestures. It hands each
 * one to the caller, which decides what the controller does about it. */
typedef void (*ShortcutSink)(const ShortcutEvent *event);

typedef struct {
    ShortcutSink shortcut;
    RemapSink remap;
} ShortcutHandlers;

/* controls is NULL when there is no sample; that lets go of every chord. */
void shortcuts_update(uint32_t elapsed, const Controls *controls, bool local_mapping,
                      const ShortcutHandlers *handlers);

#endif
