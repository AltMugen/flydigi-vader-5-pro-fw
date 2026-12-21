#ifndef MAIN_DISPLAY_H
#define MAIN_DISPLAY_H

#include "display/board_client.h"
#include <stdbool.h>
#include <stdint.h>

/* What the display board is asked to show. */
typedef enum {
    DISPLAY_OFF,
    DISPLAY_TRANSITION,
    DISPLAY_PROFILE,
    DISPLAY_IDLE,
    DISPLAY_DOCK,
    DISPLAY_CALIBRATION
} DisplayMode;

/* What display.c keeps. It is declared here for the tests, which set it up
 * and read it; nothing else does. */
typedef struct {
    /* What set_display() or force_display() last asked for. Until one of
     * them is called, set is clear and the board shows DISPLAY_PROFILE. */
    DisplayMode mode;
    bool set;
    /* The request came from force_display(). icons_indicator() is told of a
     * forced DISPLAY_TRANSITION, but lights the indicator in the same cases
     * without one: it is dark only while resuming, or while off and charging
     * or on the cable. */
    bool forced;
    /* Counts the displays the board accepted. */
    uint32_t sequence;
    /* The last display the board accepted. valid says that the board still
     * shows it; update_display() sets it, and a failed exchange, a new
     * output, a pairing request and start_display() clear it. */
    BoardDisplay previous;
    bool valid;
} DisplayState;

/* Asks for a display mode; update_display() sends it on a later pass. */
void set_display(DisplayMode mode);
void force_display(DisplayMode mode);
/* Forces a mode and has it sent again. Returns what display_ready() takes. */
uint32_t start_display(DisplayMode mode);
/* True once the board accepted this mode after start_display() returned
 * before. */
bool display_ready(DisplayMode mode, uint32_t before);

/* For the other files of display/. */
/* Whether the board's indicator is lit, from the status as it is now. */
bool board_indicator(void);
/* Sends the display to the board when it changed, or in any case if forced. */
void update_display(bool force);
/* Makes the next update_display() send the display again. */
void display_invalidate(void);

#endif
