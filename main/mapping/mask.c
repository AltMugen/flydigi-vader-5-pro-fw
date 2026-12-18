#include "motion.h"
#include "curves.h"

enum { MASK_LT = 1, MASK_RT = 2, MASK_LEFT = 4, MASK_RIGHT = 8 };

void mask_axes(MappingResult *out)
{
    uint8_t mask = layer.id < 4 ? motion_mapping.suppressed[layer.id] : 0;
    if (!layer.lt_enabled || !layer.lt_count)
        mask &= ~MASK_LT;
    if (!layer.rt_enabled || !layer.rt_count)
        mask &= ~MASK_RT;
    if (!layer.left_enabled || !layer.left || !layer.left->count)
        mask &= ~MASK_LEFT;
    if (!layer.right_enabled || !layer.right || !layer.right->count)
        mask &= ~MASK_RIGHT;
    if (motion_mapping.mouse_enabled && motion_mapping.exclusive)
        mask |= motion_mapping.mouse_stick ? MASK_RIGHT : MASK_LEFT;
    if (mask & MASK_LT)
        out->lt = 0;
    if (mask & MASK_RT)
        out->rt = 0;

    /* A suppressed stick can still receive gyro input. */
    if (mask & MASK_LEFT) {
        out->sticks[0] = 0;
        out->sticks[1] = 0;
        if (curves.gyro.enabled && curves.gyro.options.target == 1) {
            out->sticks[0] = axes.gyro.stick_x;
            out->sticks[1] = axes.gyro.stick_y;
        }
    }
    if (mask & MASK_RIGHT) {
        out->sticks[2] = 0;
        out->sticks[3] = 0;
        if (curves.gyro.enabled && curves.gyro.options.target == 2) {
            out->sticks[2] = axes.gyro.stick_x;
            out->sticks[3] = axes.gyro.stick_y;
        }
    }
}
