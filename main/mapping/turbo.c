#include "runtime.h"

enum { TURBO_IDLE, TURBO_DOWN, TURBO_UP };

void start_turbo(uint8_t key, uint16_t interval, MappingRuntime *rt)
{
    if (!rt)
        return;
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (!turbo->phase) {
            turbo->button = key;
            turbo->interval = interval ? interval : 1;
            turbo->phase = TURBO_DOWN;
            turbo->remaining = turbo->interval * 10;
            hold_button(rt, key);
            return;
        }
    }
}

void run_turbo(MappingRuntime *rt, uint32_t elapsed)
{
    if (!rt)
        return;
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (!turbo->phase)
            continue;
        if (turbo->remaining > elapsed) {
            turbo->remaining -= elapsed;
        } else {
            turbo->remaining = 0;
            if (turbo->phase == TURBO_DOWN) {
                turbo->phase = TURBO_UP;
                turbo->remaining = turbo->interval * 10;
                release_button(rt, turbo->button);
            } else if (turbo->phase == TURBO_UP) {
                turbo->phase = TURBO_DOWN;
                turbo->remaining = turbo->interval * 10;
                hold_button(rt, turbo->button);
            }
        }
    }
}

void clear_turbo(MappingRuntime *rt)
{
    if (!rt)
        return;
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase) {
            if (turbo->phase == TURBO_DOWN)
                release_button(rt, turbo->button);
            turbo->button = 0;
            turbo->phase = TURBO_IDLE;
            turbo->remaining = 0;
            turbo->interval = 0;
        }
    }
}
