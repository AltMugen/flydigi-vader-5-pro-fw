#ifndef MAIN_MODE_SWITCH_H
#define MAIN_MODE_SWITCH_H

#include "system/modes.h"
#include <stdbool.h>

/* A change of connection mode: the display is told to go dark, the new mode
 * is queued for flash, and once the display has answered or its time is up
 * the board loses power and the controller restarts into the new mode. */

void mode_switch_init(void);
/* Starts the change to this mode. A second call while one is under way does
 * nothing. */
void notify_mode_change(ConnectionMode mode);
/* True from notify_mode_change() until the restart: the next start resumes
 * rather than boots. */
bool resume_pending(void);
/* Finishes the change when its time has come. Says whether a change is
 * waiting for the display, which takes the whole pass of power_update(). */
bool mode_switch_poll(void);

#endif
