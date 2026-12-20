#ifndef MAIN_COMPANION_POWER_H
#define MAIN_COMPANION_POWER_H

#include <stdbool.h>

/* What the display board reports about power and about a host on the cable,
 * and what follows from it for the link. protocol/companion.h declares
 * companion_status(), which takes a report, and the two getters of its
 * bytes. */

void companion_power_init(void);
/* The display board has power from the cable or the dock. */
bool companion_powered(void);
/* The controller is not switched on: it woke up and has not been confirmed
 * to start, or it only shows that it is charging. */
bool controller_inactive(void);

#endif
