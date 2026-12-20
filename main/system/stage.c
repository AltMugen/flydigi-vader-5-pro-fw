#include "system/stage.h"
#include "system/factory.h"
#include "system/power_state.h"
#include "system/status.h"

static struct {
    StartupStage selected;    /* what the last request asked for */
    StartupStage applied;     /* what stage_update() has begun */
    ServiceSequence sequence; /* for STAGE_SEQUENCE, from start_power_sequence() */
} stage;

void set_startup_stage(StartupStage next)
{
    stage.selected = next;
    stage.sequence = SEQUENCE_NONE;
    status_stage(next);
}

void start_power_sequence(StartupStage next, ServiceSequence sequence)
{
    stage.selected = next;
    stage.sequence = sequence;
    status_stage(next);
}

StartupStage startup_stage(void)
{
    return stage.selected;
}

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
            sequence_begin(stage.sequence);
            break;
        case STAGE_FACTORY:
            factory_enter();
            break;
        default:
            break;
    }
    /* Read again: a step above may have selected another stage. */
    stage.applied = stage.selected;
}

void stage_update(void)
{
    if (stage.selected != stage.applied)
        apply_stage(stage.applied, stage.selected);
}
