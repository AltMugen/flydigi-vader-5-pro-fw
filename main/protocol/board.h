#ifndef MAIN_BOARD_PROTOCOL_H
#define MAIN_BOARD_PROTOCOL_H

#include "input/inputs.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t version[2], ready;
} BoardIdentity;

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

bool identify_board(const uint8_t *version, BoardIdentity *identity, uint8_t model);
bool board_version(const uint8_t *version, uint8_t *out, uint8_t model);
bool board_select(uint8_t group, BoardAction action, const void *serial, uint8_t length);
bool board_pair(BoardAction action);
bool board_display(const BoardDisplay *display);
bool board_exchange(const CompanionOutput *output, BoardReport *report, bool slow);
bool upload_animation(const uint8_t *data, uint16_t length);
bool upload_colors(const uint8_t *data, uint16_t length);

#endif
