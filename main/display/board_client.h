#ifndef MAIN_BOARD_CLIENT_H
#define MAIN_BOARD_CLIENT_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* The frames to and from the display board. A call is true when the board's
 * answer is well formed and does not turn the request down. board_exchange()
 * without an output sends nothing and only reads the board's report. */

/* What the display board is told to show. The transport is drawn by
 * display/icons.c, link is a LinkStatus and mode a DisplayMode. */
typedef struct {
    uint8_t transport, link, enabled, battery, mode;
} BoardDisplay;

typedef struct {
    uint8_t pairing;
    uint8_t buttons[4], power, link, status;
    CompanionFeedback feedback;
} BoardReport;

/* The action byte of board_select() and board_pair(). */
typedef enum { BOARD_OFF, BOARD_CONNECT, BOARD_PAIR } BoardAction;

/* Asks the board for its version and puts its two bytes in out. The board is
 * told the version of this firmware, the model and the serial. */
bool board_version(const uint8_t *version, uint8_t *out, uint8_t model);
bool board_select(uint8_t group, BoardAction action, const void *serial, uint8_t length);
bool board_pair(BoardAction action);
bool board_display(const BoardDisplay *display);
bool board_exchange(const CompanionOutput *output, BoardReport *report, bool slow);
bool upload_animation(const uint8_t *data, uint16_t length);
#ifdef F5_DYNAMIC_LIGHTING
/* One of the two acknowledged chunks of a ten-LED RGB frame. */
bool upload_rgb_chunk(const uint8_t colors[30], uint8_t index);
#endif
bool upload_colors(const uint8_t *data, uint16_t length);

#endif
