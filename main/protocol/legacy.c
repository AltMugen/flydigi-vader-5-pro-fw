#include "legacy.h"
#include "transport.h"

static Inputs latest, reported;

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending)
{
    if (!frame)
        return 0;
    if (priority == 1)
        queue_priority(frame);
    else
        queue_frame(frame, allow_pending != 0);
    return 1;
}

void save_inputs(const Inputs *inputs)
{
    if (!inputs)
        return;
    latest = *inputs;
    reported = *inputs;
    if (inputs->controls.mapped.valid)
        update_legacy_reports(inputs);
}

const Inputs *latest_inputs(void)
{
    return &latest;
}

const Inputs *reported_inputs(void)
{
    return &reported;
}
