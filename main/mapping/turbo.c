#include "mapping/turbo.h"
#include "mapping/actions.h"
#include <stdbool.h>

/* Turbo.phase */
typedef enum { TURBO_IDLE, TURBO_DOWN, TURBO_UP } TurboPhase;

/* Turbo.interval counts units of 10 ms; the button is down for one interval
 * and up for the next. */
enum { TURBO_INTERVAL_MS = 10 };

static void start_turbo(MappingRuntime *rt, uint8_t key, uint16_t interval)
{
    if (!rt)
        return;
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (!turbo->phase) {
            turbo->button = key;
            turbo->interval = interval ? interval : 1;
            turbo->phase = TURBO_DOWN;
            turbo->remaining = turbo->interval * TURBO_INTERVAL_MS;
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
                turbo->remaining = turbo->interval * TURBO_INTERVAL_MS;
                release_button(rt, turbo->button);
            } else if (turbo->phase == TURBO_UP) {
                turbo->phase = TURBO_DOWN;
                turbo->remaining = turbo->interval * TURBO_INTERVAL_MS;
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

void add_turbo_owner(MappingRuntime *rt, const MappingConfig *config, uint8_t key,
                     uint16_t interval, uint8_t source)
{
    if (config->version < 10 || source >= OWNER_LIMIT) {
        start_turbo(rt, key, interval);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase && turbo->button == key) {
            turbo->owners |= UINT64_C(1) << source;
            return;
        }
    }
    start_turbo(rt, key, interval);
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

void remove_turbo_owner(MappingRuntime *rt, const MappingConfig *config, uint8_t key,
                        uint8_t source)
{
    if (config->version >= 10 && source < OWNER_LIMIT) {
        for (int i = 0; i < 2; ++i) {
            Turbo *turbo = &rt->turbo[i];
            if (turbo->phase && turbo->button == key && !release_last_owner(turbo, source))
                return;
        }
    }
    stop_turbo(rt, key);
}
