#ifndef MAIN_DISPLAY_LINK_H
#define MAIN_DISPLAY_LINK_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* Between two version requests to the board. */
enum { PROBE_INTERVAL_MS = 10 };

/* Asks the board for its version; true when it answered. */
bool link_probe(uint8_t *version);
/* After a wake-up: polls the board for a fifth of a second and is true when
 * it answered every time and reported neither power nor a link. */
bool check_wake_input(void);
/* At startup: reads the board's version, sends the display and waits for
 * five equal reports in a row. False when they did not come. */
bool startup_indicator(void);
/* One pass of the exchange with the board: a pairing request, an upload, or
 * the display and the board's report. */
void display_poll(Inputs *inputs);
/* Keep an animation or a set of colours for a later pass to send. False
 * when there is no data or it does not fit. */
bool send_animation(const void *data, uint16_t length);
bool send_colors(const void *data, uint16_t length);
#ifdef F5_DYNAMIC_LIGHTING
/* True while an animation or colour upload waits for the next display poll. */
bool display_upload_pending(void);
#endif

#endif
