#ifndef MAIN_BOARD_PROTOCOL_H
#define MAIN_BOARD_PROTOCOL_H

#include "input/inputs.h"

typedef struct {
    uint8_t version[2], ready;
} BoardIdentity;

typedef struct {
    uint8_t transport, link, enabled, battery, mode;
} BoardDisplay;

typedef struct {
    uint8_t pairing;
    uint8_t buttons[4], power, link, status;
    CompanionFeedback feedback;
} BoardReport;

int identify_board(const uint8_t *version, BoardIdentity *identity, uint8_t model);
int board_version(const uint8_t *version, uint8_t *out, uint8_t model);
int board_select(uint8_t mode, uint8_t action, const void *serial, uint8_t length);
int board_pair(uint8_t action);
int board_display(const BoardDisplay *display);
int board_exchange(const CompanionOutput *output, BoardReport *report, uint8_t slow);
int upload_animation(const uint8_t *data, uint16_t length);
int upload_colors(const uint8_t *data, uint16_t length);

#endif
