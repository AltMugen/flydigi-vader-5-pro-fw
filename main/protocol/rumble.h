#ifndef MAIN_RUMBLE_H
#define MAIN_RUMBLE_H

#include "base/frame.h"
#include <stdint.h>

void clear_output(void);
void apply_rumble(const uint8_t *frame);
void rumble_update(Inputs *inputs);

#endif
