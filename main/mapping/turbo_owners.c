#include "runtime.h"
#include <stdbool.h>

enum { TURBO_IDLE, TURBO_DOWN, TURBO_UP };

void add_turbo_owner(uint8_t key, uint16_t interval, MappingRuntime *rt, uint8_t source)
{
    if (mapping_config.version < 10 || source >= 64) {
        start_turbo(key, interval, rt);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase && turbo->button == key) {
            turbo->owners |= UINT64_C(1) << source;
            return;
        }
    }
    start_turbo(key, interval, rt);
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase && turbo->button == key)
            turbo->owners = UINT64_C(1) << source;
    }
}

static bool release_last_owner(Turbo *turbo, uint8_t source)
{
    turbo->owners &= ~(UINT64_C(1) << source);
    if (turbo->owners)
        return false;
    return true;
}

static void stop_turbo(MappingRuntime *rt, uint8_t key)
{
    if (!rt)
        return;
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->button == key && turbo->phase) {
            if (turbo->phase == TURBO_DOWN)
                release_button(rt, key);
            turbo->button = 0;
            turbo->phase = TURBO_IDLE;
            turbo->remaining = 0;
            turbo->interval = 0;
            return;
        }
    }
}

void remove_turbo_owner(uint8_t key, MappingRuntime *rt, uint8_t source)
{
    if (mapping_config.version >= 10 && source < 64) {
        for (int i = 0; i < 2; ++i) {
            Turbo *turbo = &rt->turbo[i];
            if (turbo->phase && turbo->button == key &&
                !release_last_owner(turbo, source))
                return;
        }
    }
    stop_turbo(rt, key);
}
