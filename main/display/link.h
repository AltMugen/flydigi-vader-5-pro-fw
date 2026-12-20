#ifndef MAIN_DISPLAY_LINK_H
#define MAIN_DISPLAY_LINK_H

#include "input/inputs.h"
#include <stdint.h>

/* Between two version requests to the board. */
enum { PROBE_INTERVAL_MS = 10 };

/* Asks the board for its version; true when it answered. */
int link_probe(uint8_t *version);
int check_wake_input(void);
int startup_indicator(void);
/* One pass of the exchange with the board: a pairing request, an upload, or
 * the display and the board's report. */
void lights_update(Inputs *inputs);
int send_animation(const void *data, uint16_t length);
int send_colors(const void *data, uint16_t length);

#endif
