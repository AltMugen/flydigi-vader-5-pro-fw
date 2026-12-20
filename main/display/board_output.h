#ifndef MAIN_BOARD_OUTPUT_H
#define MAIN_BOARD_OUTPUT_H

#include <stdbool.h>
#include <stdint.h>

/* What select_output() sets the display board up for. */
typedef enum {
    OUTPUT_OFF,
    OUTPUT_BLUETOOTH,       /* CONNECTION_BLUETOOTH over the air */
    OUTPUT_BLUETOOTH_ALIAS, /* CONNECTION_BLUETOOTH_ALIAS over the air */
    OUTPUT_SWITCH,
    OUTPUT_FLASHPLAY,
    OUTPUT_WIRED,   /* the dongle modes, the cable and the factory test */
    OUTPUT_SHUTDOWN /* what the power-off sequence selects */
} OutputMode;

/* The action byte of board_select() and board_pair(). */
typedef enum { BOARD_OFF, BOARD_CONNECT, BOARD_PAIR } BoardAction;

/* The types take_display_event() hands out. */
enum { DISPLAY_EVENT_SHUTDOWN = 2 /* the board answered again after OUTPUT_SHUTDOWN */ };

typedef struct {
    uint8_t type, data[4], length;
} DisplayEvent;

enum { EVENT_CAPACITY = 4 };

/* Switching the board off for OUTPUT_SHUTDOWN: wait, tell it to switch off
 * until it accepts or the retries run out, then wait for it to answer a
 * version request. */
typedef enum {
    SHUTDOWN_IDLE,
    SHUTDOWN_SETTLE,
    SHUTDOWN_SWITCH_OFF,
    SHUTDOWN_CONFIRM
} ShutdownStage;

/* What board_output.c keeps. It is declared here for the tests, which set
 * it up and read it; nothing else does. */
typedef struct {
    /* What select_output() set the board up for. */
    OutputMode mode;

    /* Switching the board off. select_output(OUTPUT_SHUTDOWN) starts it and
     * poll_shutdown() carries it on. retries is how often the board may
     * still refuse; the rest are ticks: when the settling began, and the
     * last switch-off and the last version request that were sent. */
    struct {
        ShutdownStage stage;
        uint8_t retries;
        uint32_t start, last_off, last_version;
    } shutdown;

    /* What the board driver has to tell the app, oldest at head. Filled by
     * poll_shutdown(), emptied by take_display_event() and by OUTPUT_OFF. */
    struct {
        DisplayEvent queue[EVENT_CAPACITY];
        uint8_t head, tail, count;
    } events;
} BoardOutput;

/* Sets the display board up for an output. Any mode but OUTPUT_OFF and
 * OUTPUT_SHUTDOWN takes most of a second and up to four. A value past the
 * enumeration is ignored. */
void select_output(OutputMode mode);
bool display_event_pending(void);
/* Takes the oldest event; false when there is none. */
bool take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);

/* For the other files of display/. */
OutputMode board_output_mode(void);
/* One step of switching the board off, if that is under way. */
void poll_shutdown(void);

#endif
