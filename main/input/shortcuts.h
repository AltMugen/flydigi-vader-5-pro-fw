#ifndef MAIN_SHORTCUTS_H
#define MAIN_SHORTCUTS_H

#include "inputs.h"
#include "buttons.h"
#include <stdbool.h>

uint8_t shortcut_button(uint8_t button);

/* The keys a local mapping can name: the standard ones, then the extra ones. */
enum { STANDARD_KEYS = 14, LOCAL_KEYS = 22 };

/* Local remapping: Mode held with an extra button and a target. A binding is
 * reported once the hold is complete; the other kinds only trace progress. */
typedef enum {
    REMAP_IGNORED,   /* local mapping is off */
    REMAP_CANDIDATE, /* an extra button was picked */
    REMAP_HOLD,      /* a pair is being held */
    REMAP_BUTTON,    /* bind the extra button to a key */
    REMAP_STICK,     /* bind the extra button to a stick direction */
} RemapKind;

typedef struct {
    uint8_t kind, from, to;
} RemapEvent;

typedef void (*RemapSink)(const RemapEvent *event);

void remap_init(void);
uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4], uint8_t valid, int elapsed,
                     bool enabled, RemapSink on_remap);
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
    uint8_t trigger;
    uint8_t action;
    uint8_t argument;
} ShortcutEvent;

/* This module only recognises chords and remapping gestures. It hands each
 * one to the caller, which decides what the controller does about it. */
typedef void (*ShortcutSink)(const ShortcutEvent *event);

typedef struct {
    ShortcutSink shortcut;
    RemapSink remap;
} ShortcutHandlers;

void shortcuts_update(uint32_t elapsed, Inputs *inputs, bool local_mapping,
                      const ShortcutHandlers *handlers);

#endif
