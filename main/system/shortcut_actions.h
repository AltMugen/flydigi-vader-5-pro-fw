#ifndef MAIN_SHORTCUT_ACTIONS_H
#define MAIN_SHORTCUT_ACTIONS_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* What shortcut_actions.c keeps between passes. It is declared here for the
 * tests, which set up a pending reset; nothing else reads it. */
typedef struct {
    /* Where the mode switch stands, SWITCH_UNREAD while the buttons have not
     * been read. Set on every pass. */
    SwitchPosition mode_switch;
    /* A factory reset was asked for and follows when reset_delay_ms has run
     * down. */
    bool reset_pending;
    uint16_t reset_delay_ms;
} ShortcutActions;

/* Recognises the button chords in this pass's controls and acts on them.
 * mode_switch is where the switch stands in the same pass. */
void shortcuts_step(uint32_t elapsed, const Controls *controls, SwitchPosition mode_switch);

#endif
