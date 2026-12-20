#ifndef MAIN_INPUT_ACTIVITY_H
#define MAIN_INPUT_ACTIVITY_H

#include "base/frame.h"
#include <stdbool.h>

void activity_init(void);
/* Whether somebody uses the controller: a button has changed since the sample
 * before, or a stick is held far out. The first sample with valid buttons
 * counts as a change. */
bool activity_detect(const Controls *controls);

#endif
