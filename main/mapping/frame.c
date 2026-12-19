#include "mapping.h"
#include "engine.h"

const uint32_t empty_output = 0;

void select_feedback(const FeedbackSources *sources, Feedback *out)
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

static inline uint16_t expand_trigger(uint8_t value)
{
    return value == 255 ? 1023 : value << 2;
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
