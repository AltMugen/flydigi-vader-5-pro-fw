#include "mapping.h"
#include "engine.h"
#include "version.h"
#include "storage/cache.h"
#include "protocol/log.h"

static uint8_t loaded;

void mapping_init(void)
{
    loaded = 0;
    engine_init();
}

void mapping_info(MappingInfo *info)
{
    get_version(info);
}

void mapping_reload(const MappingRequest *request)
{
    if (!request->record || request->size <= MAPPING_HEADER) {
        trace_log("mbx Mp RlFail null");
        return;
    }
    if (engine_load(request->record + MAPPING_HEADER, request->size - MAPPING_HEADER)) {
        trace_log("mbx Mp RlFail load");
        return;
    }
    loaded = 1;
}

void mapping_update(uint16_t elapsed, Inputs *inputs)
{
    mapping_drain();
    if (!loaded || !inputs)
        return;
    FeedbackSources sources = {inputs->feedback_left, inputs->feedback_right,
                               inputs->companion.feedback.left, inputs->companion.feedback.right,
                               inputs->companion.feedback_enabled};
    Feedback feedback;
    select_feedback(&sources, &feedback);
    inputs->controls.left = feedback.left;
    inputs->controls.right = feedback.right;
    inputs->controls.local_left = feedback.local_left;
    inputs->controls.local_right = feedback.local_right;
    inputs->feedback_active = feedback.active;
    apply_mapping(&inputs->controls, elapsed);
    if (!feedback.left)
        inputs->controls.mapped.left = 0;
    if (!feedback.right)
        inputs->controls.mapped.right = 0;
}
