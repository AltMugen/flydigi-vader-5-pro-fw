#ifndef MAIN_PROTOCOL_H
#define MAIN_PROTOCOL_H

#include "base/frame.h"

void protocol_init(void);
void protocol_update(Inputs *inputs);

/* A frame from the radio chip is about to be taken. A command that still waits
 * for room for its reply does not count. Provided by the app. */
void protocol_frame_received(const uint8_t *frame);

#endif
