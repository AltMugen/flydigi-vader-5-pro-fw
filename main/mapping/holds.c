#include "runtime.h"

int8_t mouse_delta(int16_t *sum, int8_t delta)
{
    if (delta) {
        *sum = (int16_t)(*sum + delta);
        int16_t steps = 0;
        if (*sum >= 20) {
            do {
                *sum -= 20;
                ++steps;
            } while (*sum >= 20);
        } else {
            while (*sum <= -20) {
                *sum += 20;
                --steps;
            }
        }
        if (steps > INT8_MAX)
            return INT8_MAX;
        if (steps < INT8_MIN)
            return INT8_MIN;
        return (int8_t)steps;
    }
    *sum = 0;
    return 0;
}

void hold_button(MappingRuntime *rt, uint8_t button)
{
    if (!rt || button >= KEY_COUNT)
        return;
    if (rt->holds[button] < UINT8_MAX) {
        ++rt->holds[button];
        rt->held |= 1u << button;
    }
}

void release_button(MappingRuntime *rt, uint8_t button)
{
    if (!rt || button >= KEY_COUNT || !rt->holds[button])
        return;
    if (!--rt->holds[button])
        rt->held &= ~(1u << button);
}

void clear_buttons(MappingRuntime *rt)
{
    if (rt) {
        memset(rt->holds, 0, sizeof rt->holds);
        rt->held = 0;
    }
}
