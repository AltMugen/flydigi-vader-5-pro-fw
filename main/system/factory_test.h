#ifndef MAIN_FACTORY_TEST_H
#define MAIN_FACTORY_TEST_H

#include "base/frame.h"
#include <stdint.h>

/* Runs the factory test: the scheduler calls factory_update() on every pass of
 * STAGE_FACTORY, and it carries out what factory.h has queued. */

void factory_init(void);
/* What the stage change calls on the way in and on the way out. */
void factory_enter(void);
void factory_exit(void);
void factory_update(uint16_t elapsed, Inputs *inputs);

#endif
