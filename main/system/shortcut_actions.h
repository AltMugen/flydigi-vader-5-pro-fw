#ifndef MAIN_SHORTCUT_ACTIONS_H
#define MAIN_SHORTCUT_ACTIONS_H

#include "input/inputs.h"
#include <stdbool.h>
#include <stdint.h>

/* What shortcut_actions.c keeps between passes. It is declared here for the
 * tests, which set up a pending reset; nothing else reads it. */
typedef struct {
    /* Where the mode switch stands, a SwitchPosition, or 0 while the buttons
     * have not been read. Set on every pass. */
    uint8_t mode_switch;
    /* A factory reset was asked for and follows when reset_delay_ms has run
     * down. */
    bool reset_pending;
    uint16_t reset_delay_ms;
} ShortcutActions;

/* Recognises the button chords in this pass's inputs and acts on them. */
void shortcuts_step(uint32_t elapsed, Inputs *inputs);

#endif
