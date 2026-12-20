#ifndef MAIN_RADIUS_TABLES_H
#define MAIN_RADIUS_TABLES_H

#include "base/side.h"
#include <stdint.h>

/* Ten radii from the center to the end of travel, and 72 directions. */
enum { RADIUS_LEVELS = 10, RADIUS_SECTORS = 72 };

typedef uint16_t RadiusTable[RADIUS_LEVELS][RADIUS_SECTORS];

/* What each stick reports at those radii and directions. radius_tables.c says
 * how the tables are laid out. */
extern const RadiusTable radius_tables[SIDES];

#endif
