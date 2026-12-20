#ifndef MAIN_BOARD_PAIRING_H
#define MAIN_BOARD_PAIRING_H

#include <stdbool.h>
#include <stdint.h>

/* What board_pairing.c keeps. It is declared here for the tests, which set
 * it up and read it; nothing else does. */
typedef struct {
    /* Codes are acted on in this output mode. Set when an output is
     * selected, cleared when the board is switched off. */
    bool allowed;
    /* A code has arrived since the output was selected. */
    bool seen;
    /* The last code, and how often the code changed or repeated, up to 255.
     * Kept for the host. */
    uint8_t last, changes, repeats;
    /* request_pairing_display() was called; the next pass asks the board. */
    bool requested;
    /* The board is left alone after a pairing request, from the tick in
     * start; last_probe is the tick of the last version request. */
    bool waiting;
    uint32_t start, last_probe;
} BoardPairing;

/* Asks the board to pair on the next pass, unless a request is under way. */
void request_pairing_display(void);
uint8_t pairing_code(void);
bool pairing_enabled(void);
uint8_t pairing_changes(void);
uint8_t pairing_repeats(void);

/* For the other files of display/. */

/* An output was selected: forget the last code and say whether codes are
 * acted on from here. */
void board_pairing_begin(bool allowed);
/* The board is switched off: drop the request and the wait as well. */
void board_pairing_stop(void);
/* Leave the board alone until it answers a version request or the wait
 * runs out. */
void board_pairing_wait(void);
/* Takes the pairing byte of a board report. */
void handle_pairing_code(uint8_t code);
/* Sends a waiting request or counts the wait down. True when this pass
 * belongs to pairing and nothing else may talk to the board. */
bool board_pairing_service(void);

#endif
