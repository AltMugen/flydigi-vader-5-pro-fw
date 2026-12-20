#include "curves.h"
#include <stdbool.h>

void update_curve_state(int16_t lx, int16_t ly, int16_t rx, int16_t ry, uint16_t lt, uint16_t rt,
                        const AxisPair *gyro, uint8_t left, uint8_t right, uint8_t local_left,
                        uint8_t local_right, uint32_t time)
{
    axes.left_stick.input.x = lx;
    axes.left_stick.input.y = ly;
    axes.right_stick.input.x = rx;
    axes.right_stick.input.y = ry;
    axes.lt.input = lt;
    axes.rt.input = rt;
    if (gyro) {
        axes.gyro.sample.x = gyro->x;
        axes.gyro.sample.y = gyro->y;
    } else {
        axes.gyro.sample.x = 0;
        axes.gyro.sample.y = 0;
    }
    axes.left = left;
    axes.right = right;
    axes.local_left = local_left;
    axes.local_right = local_right;
    axes.time = time;
    curve_tick(&axes);
}

void select_curve_input(KeyReader read, const MappingInput *input)
{
    const GyroCurve *gyro = &curves.gyro;
    GyroState *state = &axes.gyro;
    _Bool active = 0;
    if (!gyro->enabled || !gyro->options.target) {
        state->active = 0;
        return;
    }

    for (int i = 0; i < 4; ++i) {
        const MotionKey *key = &gyro->keys[i];
        uint8_t down = 0;
        _Bool valid = read && input && key->key != UINT8_MAX && key->key < KEY_COUNT;
        if (valid)
            down = read(input, key->key);

        if (key->mode == 1) {
            if (down && !state->previous[i])
                state->latched[i] = !state->latched[i];
            if (!active)
                active = state->latched[i];
        } else if (!active && valid) {
            active = down;
        }
        state->previous[i] = down;
    }
    state->active = active;
}

static bool fits_mouse_report(int32_t pixels)
{
    if (pixels >= INT8_MIN)
        return pixels <= INT8_MAX;
    return false;
}

int8_t filter_mouse(int32_t delta, int32_t *fraction, int32_t *position, int32_t *center,
                    uint32_t margin)
{
    int32_t current = *position + delta;
    *position = current;
    int32_t anchor = *center;
    int32_t low = anchor - (int32_t)margin;
    int32_t high = anchor + (int32_t)margin;
    int32_t movement = 0;

    if (current < low || current > high) {
        /* Only the part outside the window moves both it and the cursor. */
        int32_t edge = current < low ? low : high;
        movement = current - edge;
        *center += movement;
    } else {
        int32_t step = (int32_t)(margin / 48);
        step = step > 1 ? step : 1;
        int32_t drift = current - anchor;
        int32_t negative = -step;
        if (drift > step)
            *position = current - step;
        else if (drift < negative)
            *position = current + step;
        else
            *position = anchor;
    }

    /* Keep 1/256 pixel units between reports. Discard the carry on saturation. */
    int32_t sum = *fraction + movement;
    int32_t pixels = sum < 0 ? -((-sum) >> 8) : sum >> 8;
    *fraction = sum - pixels * 256;
    if (!fits_mouse_report(pixels)) {
        *fraction = 0;
        pixels = pixels < 0 ? INT8_MIN : INT8_MAX;
    }
    return (int8_t)pixels;
}
