#include "system/stage.h"
#include "system/status.h"
#include "base/util.h"

static const ServiceSequence services[] = {
    [SERVICE_MAIN_UPDATE] = SEQUENCE_MAIN_UPDATE,
    [SERVICE_RADIO_UPDATE] = SEQUENCE_RADIO_UPDATE,
    [SERVICE_POWER_OFF] = SEQUENCE_OFF,
    [SERVICE_WAIT] = SEQUENCE_WAIT,
};

/* What the last request asked for. Only the functions below change it; nothing
 * but the start-up of the image clears it. */
static struct {
    StartupStage selected;
    ServiceSequence sequence; /* for STAGE_SEQUENCE, from request_service() */
} stage;

static void select_stage(StartupStage next, ServiceSequence sequence)
{
    stage.selected = next;
    stage.sequence = sequence;
    status_stage(next);
}

void set_startup_stage(StartupStage next)
{
    select_stage(next, SEQUENCE_NONE);
}

bool request_service(ServiceRequest request)
{
    if (request >= ARRAY_SIZE(services))
        return false;
    select_stage(STAGE_SEQUENCE, services[request]);
    return true;
}

StartupStage startup_stage(void)
{
    return stage.selected;
}

ServiceSequence selected_sequence(void)
{
    return stage.sequence;
}
