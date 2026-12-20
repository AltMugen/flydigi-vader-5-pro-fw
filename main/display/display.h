#ifndef MAIN_DISPLAY_H
#define MAIN_DISPLAY_H

#include "system/status.h"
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

void show_pairing(void);
void set_display(uint8_t mode);
void force_display(uint8_t mode);
uint32_t start_display(uint8_t mode);
int display_ready(uint8_t mode, uint32_t before);

/* For the other files of display/. */
/* Whether the board's indicator is lit, from the status as it is now. */
uint8_t board_indicator(void);
/* Sends the display to the board when it changed, or in any case if forced. */
void update_display(uint8_t force);
/* Makes the next update_display() send the display again. */
void display_invalidate(void);

#endif
