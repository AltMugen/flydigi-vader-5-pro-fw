#ifndef MAIN_INPUT_OVERRIDES_H
#define MAIN_INPUT_OVERRIDES_H

#include "base/frame.h"
#include <stdint.h>

/* Values a host puts in place of what the scan read, until they are
 * cleared. */
void clear_overrides(void);
void override_controls(uint8_t flags, const uint8_t *values, uint8_t size);
/* Writes the overridden parts over a fresh scan. */
void overrides_apply(RawAxes *axes, Switches *switches, CompanionInput *companion,
                     Controls *controls);

#endif
