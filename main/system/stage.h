#ifndef MAIN_STAGE_H
#define MAIN_STAGE_H

#include "system/modes.h"
#include "system/service_sequence.h"

/* The startup stage says what the scheduler runs: normal operation, a service
 * sequence or the factory test. A request changes it at once; what belongs to
 * leaving the old stage and entering the new one is done by stage_update() at
 * the start of the next pass. */

/* Selects a stage with no service sequence. */
void set_startup_stage(StartupStage next);
/* Selects a stage and the sequence that STAGE_SEQUENCE is to run. */
void start_power_sequence(StartupStage next, ServiceSequence sequence);
StartupStage startup_stage(void);

/* Ends the stage the last pass ran and begins the one selected since, if
 * they differ. */
void stage_update(void);

#endif
