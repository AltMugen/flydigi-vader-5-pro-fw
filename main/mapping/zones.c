#include "zones.h"

void init_zones(ZoneState *zones)
{
    if (zones)
        memset(zones, 0, sizeof *zones);
}

void reset_zones(ZoneState *zones)
{
    if (zones)
        memset(zones, 0, sizeof *zones);
}

static inline _Bool needs_trigger(uint16_t value, const uint8_t *active)
{
    /* Even a fully released trigger can still owe a release event. */
    if (value < 24 && !*active)
        return 0;
    return 1;
}

void update_zones(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                  MappingResult *out, uint32_t elapsed)
{
    if (rt && out) {
        ZoneState *state = &rt->zones;
        /* Snapshot the bindings and axes before the first action can modify them. */
        const TriggerZone *left = layer.lt;
        uint8_t lt_count = layer.lt_count;
        uint8_t lt_enabled = layer.lt_enabled;
        const TriggerZone *right = layer.rt;
        uint8_t rt_count = layer.rt_count;
        uint8_t rt_enabled = layer.rt_enabled;
        const StickZones *left_stick = layer.left;
        uint8_t left_enabled = layer.left_enabled;
        const StickZones *right_stick = layer.right;
        uint8_t right_enabled = layer.right_enabled;

        uint16_t left_value = out->lt, right_value = out->rt;
        int16_t lx = out->sticks[0], ly = out->sticks[1];
        int16_t rx = out->sticks[2], ry = out->sticks[3];

        if (lt_enabled && left && lt_count && needs_trigger(left_value, &state->trigger_active[0]))
            update_trigger_zones(left, lt_count, left_value, &state->triggers[0], rt,
                                 &state->trigger_active[0]);
        if (rt_enabled && right && rt_count &&
            needs_trigger(right_value, &state->trigger_active[1]))
            update_trigger_zones(right, rt_count, right_value, &state->triggers[1], rt,
                                 &state->trigger_active[1]);
        if (left_enabled && left_stick && left_stick->count)
            update_stick_zones(left_stick, lx, ly, &state->sticks[0], rt, &state->stick_active[0]);
        if (right_enabled && right_stick && right_stick->count)
            update_stick_zones(right_stick, rx, ry, &state->sticks[1], rt, &state->stick_active[1]);
    }
}
