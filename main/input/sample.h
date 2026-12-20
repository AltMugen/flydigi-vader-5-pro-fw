#ifndef MAIN_INPUT_SAMPLE_H
#define MAIN_INPUT_SAMPLE_H

#include "base/frame.h"

void controls_init(void);
/* One scan of the axes, the pins, the mode switch and the companion's
 * buttons, with the host's overrides on top. */
void controls_sample(RawAxes *axes, Switches *switches, CompanionInput *companion,
                     Controls *controls);

#endif
