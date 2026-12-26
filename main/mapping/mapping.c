#include "mapping/mapping.h"
#include "base/haptic_source.h"
#include "base/ram_code.h"
#include "mapping/action.h"
#include "mapping/curves.h"
#include "mapping/engine.h"
#include "mapping/format.h"
#include "mapping/hid_report.h"
#include "mapping/pad_keys.h"
#include "base/buttons.h"
#include "base/trace.h"
#include <stdbool.h>
#include <string.h>

enum { REQUEST_SLOTS = 4 };

/* The rumble asked for over this link and by the radio module. remote says
 * that the module's counts. The trigger source policy is selected separately. */
typedef struct {
    uint8_t left, right;
    uint8_t remote_left, remote_right;
    uint8_t remote;
} FeedbackSources;

/* The levels of the source that counts. local_left and local_right are for
 * the trigger motors: the grips' levels, or the triggers' own when the
 * request gave them, and 0 when the source is the radio module. */
typedef struct {
    uint8_t left, right, local_left, local_right, active;
} ChosenFeedback;

typedef struct {
    uint8_t slot; /* the profile the record belongs to; nothing reads it */
    const uint8_t *record;
    uint16_t size;
} MappingRequest;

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

static void mapping_reload(const MappingRequest *request)
{
    if (request->size <= MAPPING_HEADER) {
        trace_log("mbx Mp RlFail null");
        return;
    }
    if (engine_load(request->record + MAPPING_HEADER, request->size - MAPPING_HEADER) !=
        MAPPING_OK) {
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
    entry->slot = request->slot;
    entry->record = request->record;
    entry->size = request->size;
    q->write = (q->write + 1) % REQUEST_SLOTS;
    ++q->count;
    return true;
}

void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size)
{
    MappingRequest request = {slot, record, size};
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
    while (dequeue(&mapping.queue, &request))
        mapping_reload(&request);
}

bool mapping_clamps_stick(Side side)
{
    const CurveProfile *curves = curves_profile();
    const StickCurve *stick = side == LEFT ? &curves->left : &curves->right;
    return stick->options.clamp;
}

static void select_feedback(const FeedbackSources *sources, ChosenFeedback *out)
{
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

/* The gamepad reports carry a trigger in 8 bits, the engine works in 10. */
static inline uint8_t reduce_trigger(uint16_t value)
{
    return value >= 1023 ? 255 : value >> 2;
}

static inline uint32_t map_buttons(uint32_t raw)
{
    static const uint8_t buttons[DIGITAL_KEYS] = {
        [PAD_A] = GP_A,
        [PAD_B] = GP_B,
        [PAD_X] = GP_X,
        [PAD_Y] = GP_Y,
        [PAD_LB] = GP_LB,
        [PAD_RB] = GP_RB,
        [PAD_SELECT] = GP_SELECT,
        [PAD_START] = GP_START,
        [PAD_LS] = GP_THL,
        [PAD_RS] = GP_THR,
        [PAD_DPAD_UP] = GP_DPAD_UP,
        [PAD_DPAD_DOWN] = GP_DPAD_DOWN,
        [PAD_DPAD_LEFT] = GP_DPAD_LEFT,
        [PAD_DPAD_RIGHT] = GP_DPAD_RIGHT,
        [PAD_C] = GP_C,
        [PAD_Z] = GP_Z,
        [PAD_M1] = GP_M1,
        [PAD_M2] = GP_M2,
        [PAD_M3] = GP_M3,
        [PAD_M4] = GP_M4,
        [PAD_M5] = GP_M5,
        [PAD_M6] = GP_M6,
    };
    uint32_t mask = 0;

    for (unsigned key = 0; key < DIGITAL_KEYS; ++key)
        mask |= ((raw >> buttons[key]) & 1u) << key;
    return mask;
}

/* What the engine sees of the controls. Axes or motion that were not measured
 * in this sample read as zero. */
static MappingInput mapping_input(const Controls *controls)
{
    MappingInput input = {
        .buttons = map_buttons(controls->buttons.mask),
        .left = controls->left,
        .right = controls->right,
        .local_left = controls->local_left,
        .local_right = controls->local_right,
    };
    if (controls->axes_valid) {
        memcpy(input.sticks, controls->sticks, sizeof input.sticks);
        input.lt = expand_trigger(controls->lt);
        input.rt = expand_trigger(controls->rt);
    }
    if (controls->imu_valid) {
        memcpy(input.gyro, controls->gyro, sizeof input.gyro);
        memcpy(input.accel, controls->accel, sizeof input.accel);
    }
    return input;
}

RAM_CODE MappingStatus mapping_apply(Controls *controls, uint16_t elapsed)
{
    if (!elapsed)
        elapsed = 1;

    MappingInput input = mapping_input(controls);
    FrameResult result = {0};
    MappingStatus status = engine_step(&input, &result, elapsed);
    if (status)
        return status;

    const FeedbackResult *feedback = &result.extra.feedback;
    MappedControls *mapped = &controls->mapped;
    mapped->buttons = result.buttons;
    memcpy(mapped->sticks, result.sticks, sizeof mapped->sticks);
    mapped->lt = reduce_trigger(result.lt);
    mapped->rt = reduce_trigger(result.rt);
    mapped->left = feedback->left;
    mapped->right = feedback->right;
    mapped->status[0] = feedback->local_left;
    mapped->status[1] = feedback->local_right;
    mapped->valid = 1;

    /* make_reports() fills in no more than its flags when it has nothing to
     * send, so it starts from an empty report. */
    controls->keyboard = (KeyboardMouse){0};
    make_reports(&controls->keyboard, &result.extra);
    return MAPPING_OK;
}

RAM_CODE void mapping_update(uint16_t elapsed, const CompanionInput *companion, Feedback *feedback,
                             Controls *controls, HapticSourcePolicy policy)
{
    mapping_drain();
    if (!mapping.loaded) {
        if (feedback->direct || policy == HAPTIC_SOURCE_GAME || policy == HAPTIC_SOURCE_OFF)
            controls->mapped.status[LEFT] = controls->mapped.status[RIGHT] = 0;
        return;
    }
    FeedbackSources sources = {feedback->left, feedback->right, companion->feedback.left,
                               companion->feedback.right, companion->feedback_enabled};
    ChosenFeedback chosen;
    select_feedback(&sources, &chosen);
    controls->left = chosen.left;
    controls->right = chosen.right;
    TriggerSource source = trigger_source(policy, feedback->direct && !companion->feedback_enabled);
    feedback->direct = source == TRIGGER_SOURCE_DIRECT;
    controls->local_left = source == TRIGGER_SOURCE_DIRECT   ? feedback->lt
                           : source == TRIGGER_SOURCE_MIRROR ? chosen.local_left
                                                             : 0;
    controls->local_right = source == TRIGGER_SOURCE_DIRECT   ? feedback->rt
                            : source == TRIGGER_SOURCE_MIRROR ? chosen.local_right
                                                              : 0;
    feedback->active = chosen.active;
    mapping_apply(controls, elapsed);
    if (!chosen.left)
        controls->mapped.left = 0;
    if (!chosen.right)
        controls->mapped.right = 0;
    /* A trigger's own level of 0 is a stop, whatever its curve makes of 0. */
    if (source != TRIGGER_SOURCE_MIRROR) {
        if (!controls->local_left)
            controls->mapped.status[LEFT] = 0;
        if (!controls->local_right)
            controls->mapped.status[RIGHT] = 0;
    }
}
