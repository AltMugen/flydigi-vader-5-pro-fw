#ifndef MAIN_OUTPUT_H
#define MAIN_OUTPUT_H

/* What select_output() in display/ sets the display board up for. */
typedef enum {
    OUTPUT_OFF,
    OUTPUT_BLUETOOTH,       /* CONNECTION_BLUETOOTH over the air */
    OUTPUT_BLUETOOTH_ALIAS, /* CONNECTION_BLUETOOTH_ALIAS over the air */
    OUTPUT_SWITCH,
    OUTPUT_FLASHPLAY,
    OUTPUT_WIRED,   /* the dongle modes, the cable and the factory test */
    OUTPUT_SHUTDOWN /* what the power-off sequence selects */
} OutputMode;

#endif
