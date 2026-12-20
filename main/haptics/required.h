#ifndef MAIN_HAPTICS_REQUIRED_H
#define MAIN_HAPTICS_REQUIRED_H

#include "haptics/profile.h"

/* What the haptics code needs from the layer above, besides the motors and
 * the clock of base/. Provided by the app: the settings manager defines
 * both. */

/* The selected slot's profile. */
const HapticProfile *haptic_profile(void);
/* A request to keep an edited profile in that slot. */
void save_haptic_profile(const HapticProfile *profile);

#endif
