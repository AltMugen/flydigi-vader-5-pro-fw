#ifndef MAIN_HAPTIC_SOURCE_POLICY_H
#define MAIN_HAPTIC_SOURCE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#include "base/haptic_source.h"

HapticSourcePolicy haptic_source_policy(void);
bool haptic_source_set(HapticSourcePolicy policy);
bool haptic_triggers_off(void);

#endif
