#include "control/stage_change.h"
#include "control/factory_test.h"
#include "control/power_state.h"
#include "control/service_sequence.h"
#include "system/stage.h"

/* The stage that stage_update() has begun; the start-up of the image makes it
 * STAGE_NORMAL. */
static StartupStage applied;

static void apply_stage(StartupStage old, StartupStage now)
{
    if (old == STAGE_FACTORY && now != STAGE_FACTORY)
        factory_exit();
    if (old == STAGE_SEQUENCE && now != STAGE_SEQUENCE)
        sequence_end();
    switch (now) {
        case STAGE_NORMAL:
            power_normal();
            break;
        case STAGE_SEQUENCE:
            sequence_begin(selected_sequence());
            break;
        case STAGE_FACTORY:
            factory_enter();
            break;
        default:
            break;
    }
    /* Read again: a step above may have selected another stage. */
    applied = startup_stage();
}

void stage_update(void)
{
    StartupStage selected = startup_stage();
    if (selected != applied)
        apply_stage(applied, selected);
}
