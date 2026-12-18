#include "curves.h"

CurveProfile curves;
CurveIndex curve_index;
CurveState axes;
static int curves_ready;
static uint32_t curve_time;

int curves_init(void)
{
    if (curves_ready)
        return 0;
    default_curves(&curves);
    index_curves();
    memset(&axes.gyro, 0, sizeof axes.gyro);
    curves_ready = 1;
    return 0;
}

void reset_curves(void)
{
    memset(&axes.gyro, 0, sizeof axes.gyro);
    reset_curve_filter();
}

static inline int16_t read_axis(const MappingInput *input, uint8_t axis)
{
    if (axis == 1)
        return input->gyro[0];
    if (axis == 2)
        return input->gyro[1];
    if (axis == 3)
        return input->gyro[2];
    return 0;
}

int process_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    if (!curves_ready)
        curves_init();
    curve_time += elapsed;
    GyroAxes motion;
    const GyroAxes *gyro = NULL;
    if (curve_index.motion) {
        motion.x = read_axis(input, curves.gyro.options.axis_x);
        motion.y = read_axis(input, curves.gyro.options.axis_y);
        gyro = &motion;
    }
    profile_begin(6);
    update_curve_state(input->sticks[0], input->sticks[1], input->sticks[2], input->sticks[3],
                       input->lt, input->rt, gyro, input->left, input->right,
                       input->local_left, input->local_right, curve_time);
    profile_end(6);
    profile_begin(7);
    if (curve_index.motion)
        select_curve_input(button_down, input);
    profile_end(7);
    transform_axes(out);
    return 0;
}
