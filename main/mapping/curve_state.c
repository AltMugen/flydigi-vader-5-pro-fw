#include "curves.h"

void update_curve_state(int16_t lx, int16_t ly, int16_t rx, int16_t ry,
                        uint16_t lt, uint16_t rt, const GyroAxes *gyro, uint8_t left, uint8_t right,
                        uint8_t local_left, uint8_t local_right, uint32_t time)
{
    axes.lx = lx;
    axes.ly = ly;
    axes.rx = rx;
    axes.ry = ry;
    axes.lt = lt;
    axes.rt = rt;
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
