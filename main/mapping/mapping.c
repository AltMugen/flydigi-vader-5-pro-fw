#include "mapping/mapping.h"
#include "mapping/action.h"
#include "mapping/curves.h"
#include "mapping/engine.h"
#include "mapping/format.h"
#include "base/trace.h"
#include <stdbool.h>

enum { REQUEST_SLOTS = 4 };

typedef struct {
    MappingRequest items[REQUEST_SLOTS];
    uint8_t read, write, count;
} RequestQueue;

static struct {
    bool loaded;        /* the engine holds a mapping; set by the first reload that succeeds */
    RequestQueue queue; /* reloads asked for with mapping_enqueue(), until mapping_drain() */
} mapping;

void mapping_init(void)
{
    mapping.loaded = false;
    engine_init();
}

void mapping_info(MappingInfo *info)
{
    const MappingVersion *version = engine_version();
    info->major = version->major;
    info->minor = version->minor;
    info->build = version->build;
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
    mapping.loaded = true;
}

static inline bool enqueue(RequestQueue *q, const MappingRequest *request)
{
    if (q->count >= REQUEST_SLOTS)
        return false;
    MappingRequest *entry = q->items + q->write;
    entry->action = request->action;
    entry->slot = request->slot;
    entry->record = request->record;
    entry->size = request->size;
    q->write = (q->write + 1) % REQUEST_SLOTS;
    ++q->count;
    return true;
}

void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size)
{
    MappingRequest request = {0, slot, record, size};
    enqueue(&mapping.queue, &request);
}

static inline bool dequeue(RequestQueue *q, MappingRequest *request)
{
    if (!q->count)
        return false;
    *request = q->items[q->read];
    q->read = (q->read + 1) % REQUEST_SLOTS;
    --q->count;
    return true;
}

void mapping_drain(void)
{
    MappingRequest request;
    while (dequeue(&mapping.queue, &request)) {
        if (!request.action)
            mapping_reload(&request);
    }
}

bool mapping_clamps_stick(Side side)
{
    const StickCurve *stick = side == LEFT ? &curves.left : &curves.right;
    return stick->options.clamp;
}

static void select_feedback(const FeedbackSources *sources, Feedback *out)
{
    if (!sources || !out)
        return;
    if (sources->remote) {
        out->left = sources->remote_left;
        out->right = sources->remote_right;
        out->local_left = 0;
        out->local_right = 0;
    } else {
        out->left = sources->left;
        out->right = sources->right;
        out->local_left = sources->left;
        out->local_right = sources->right;
    }
    out->active = (out->left | out->right) != 0;
}

static inline uint8_t reduce_trigger(uint16_t value)
{
    return value >= 1023 ? 255 : value >> 2;
}

int apply_mapping(Controls *controls, uint16_t elapsed)
{
    if (!controls)
        return 2;
    MappingFrame frame = {0};
    frame.buttons = controls->buttons.mask;
    frame.buttons_valid = controls->buttons_valid;
    frame.sticks[0] = controls->sticks[0];
    frame.sticks[1] = controls->sticks[1];
    frame.sticks[2] = controls->sticks[2];
    frame.sticks[3] = controls->sticks[3];
    frame.lt = expand_trigger(controls->lt);
    frame.rt = expand_trigger(controls->rt);
    frame.axes_valid = controls->axes_valid;
    frame.gyro[0] = controls->gyro[0];
    frame.gyro[1] = controls->gyro[1];
    frame.gyro[2] = controls->gyro[2];
    frame.accel[0] = controls->accel[0];
    frame.accel[1] = controls->accel[1];
    frame.accel[2] = controls->accel[2];
    frame.imu_valid = controls->imu_valid;
    frame.left = controls->left;
    frame.right = controls->right;
    frame.local_left = controls->local_left;
    frame.local_right = controls->local_right;
    int status = engine_process(&frame, elapsed);
    if (!status) {
        controls->mapped.buttons = frame.output.buttons;
        controls->mapped.sticks[0] = frame.output.sticks[0];
        controls->mapped.sticks[1] = frame.output.sticks[1];
        controls->mapped.sticks[2] = frame.output.sticks[2];
        controls->mapped.sticks[3] = frame.output.sticks[3];
        controls->mapped.lt = reduce_trigger(frame.output.lt);
        controls->mapped.rt = reduce_trigger(frame.output.rt);
        controls->mapped.left = frame.output.left;
        controls->mapped.right = frame.output.right;
        controls->mapped.status[0] = frame.output.status[0];
        controls->mapped.status[1] = frame.output.status[1];
        controls->mapped.valid = frame.output.valid;
        controls->keyboard = frame.keyboard;
    }
    return status;
}

void mapping_update(uint16_t elapsed, Inputs *inputs)
{
    mapping_drain();
    if (!mapping.loaded || !inputs)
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
