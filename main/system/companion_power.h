#ifndef MAIN_COMPANION_POWER_H
#define MAIN_COMPANION_POWER_H

#include <stdbool.h>
#include <stdint.h>

/* What the display board reports as its link. Only two values are told apart
 * here: 0 is taken as nothing on the cable and 2 as a host on it. What 1
 * stands for is not known. */
typedef enum { COMPANION_LINK_NONE = 0, COMPANION_LINK_HOST = 2 } CompanionLink;

/* What the display board reports about power and about a host on the cable,
 * and what follows from it for the link. */

void companion_power_init(void);
/* Takes a report of the display board: whether it is active, where its power
 * comes from and its link. */
void companion_status(bool active, uint8_t power, CompanionLink link);
/* The power source of the last report, its low four bits. */
uint8_t companion_power(void);
/* The link of the last report. */
CompanionLink companion_mode(void);
/* The display board has power from the cable or the dock. */
bool companion_powered(void);
/* The controller is not switched on: it woke up and has not been confirmed
 * to start, or it only shows that it is charging. */
bool controller_inactive(void);

#endif
