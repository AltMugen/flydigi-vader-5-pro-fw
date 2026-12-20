#include "mapping/zones.h"
#include "mapping/activation.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/geometry.h"
#include <stdlib.h>
#include <stdbool.h>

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

/* Up, down, left, right, then the four diagonals in eight-way mode. */
const AngleRange direction_ranges[3][8] = {
    {{45, 135, 0}, {225, 315, 0}, {135, 225, 0}, {315, 45, 1}},
    {{67, 112, 0},
     {247, 292, 0},
     {157, 202, 0},
     {337, 22, 1},
     {112, 157, 0},
     {22, 67, 0},
     {202, 247, 0},
     {292, 337, 0}},
    {{22, 157, 0}, {202, 337, 0}, {112, 247, 0}, {292, 67, 1}}};

static inline bool entered_zone(bool was_active, bool current)
{
    if (!was_active)
        return current;
    return false;
}

void update_trigger_zones(const TriggerZone *zones, uint8_t count, uint16_t value,
                          uint16_t *previous, MappingRuntime *rt, uint8_t *active)
{
    /* Owners 0..23 are keys, 24..31 are trigger zones and 32..47 are stick zones. */
    unsigned base = previous == &rt->zones.triggers[0] ? 0 : 4;
    uint16_t filtered = zone_threshold(value, *previous, 20, 1023);
    *previous = filtered;

    uint8_t inside[4];
    for (unsigned i = 0; i < count; ++i) {
        uint16_t low = expand_trigger(zones[i].low);
        uint16_t high = expand_trigger(zones[i].high);
        inside[i] = filtered >= low && filtered <= high;
    }

    /* Release old zones before applying new actions on the same button. */
    for (unsigned i = 0; i < count; ++i) {
        bool was_active = active && (*active & (1u << i));
        if (was_active && !inside[i]) {
            const Action *action = &zones[i].action;
            uint8_t source = KEY_COUNT + base + i;

            if (mapping_config.version >= 10 &&
                (action->type == ACTION_MACRO || action->type == ACTION_TURBO))
                deactivate_action(&mapping_config, rt, action, &rt->events, source);
            else
                release_macro_action(rt, action);

            *active &= ~(1u << i);
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        bool was_active = active && (*active & (1u << i));
        if (entered_zone(was_active, inside[i])) {
            const Action *action = &zones[i].action;
            uint8_t source = KEY_COUNT + base + i;

            if (mapping_config.version >= 10 &&
                (action->type == ACTION_MACRO || action->type == ACTION_TURBO))
                activate_action(&mapping_config, rt, action, &rt->events, source, 0, 0);
            else
                press_macro_action(rt, action);

            if (active && inside[i])
                *active |= 1u << i;
        }
    }
}

static inline uint8_t zone_count(const StickZones *zones)
{
    return zones->count;
}

static inline bool radial_match(const StickZone *zone, uint8_t radius)
{
    return radius >= zone->low && radius <= zone->high;
}

static inline int8_t clip_movement(int16_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return (int8_t)value;
}

static inline bool stick_active(const uint16_t *active, uint8_t i)
{
    return active != NULL && (*active & (1u << i)) != 0;
}

static inline bool timed_action(const Action *action)
{
    return action->type == ACTION_MACRO || action->type == ACTION_TURBO;
}

static inline bool leaving(bool previous, bool current)
{
    return previous && !current;
}

static inline bool entering(bool previous, bool current)
{
    return !previous && current;
}

void update_stick_zones(const StickZones *zones, int16_t x, int16_t y, uint16_t *previous,
                        MappingRuntime *rt, uint16_t *active)
{
    uint8_t base = previous == &rt->zones.sticks[0] ? 8 : 16;
    uint8_t radius = zone_threshold(axis_ratio(x, y), *previous, 5, 255);
    *previous = radius;

    /* Adjacent sectors share their boundary. Sum before clipping to mouse range. */
    bool inside[8];
    int16_t dy = 0, dx = 0;
    bool was_moving = false, moving = false;
    for (uint8_t i = 0; i < zone_count(zones); ++i) {
        const StickZone *zone = &zones->zones[i];
        bool radial = radial_match(zone, radius);
        bool angular = in_sector(x, y, zones->mode, zone->sector);
        inside[i] = radial ? angular : false;
        if (zone->action.type == ACTION_MOVE) {
            if (active && (*active & (1u << i)))
                was_moving = true;
            if (inside[i]) {
                dx = (int16_t)(dx + zone->action.x);
                dy = (int16_t)(dy + zone->action.y);
                moving = true;
            }
        }
    }

    for (uint8_t i = 0; i < zones->count; ++i) {
        bool was_active = active && (*active & (1u << i));
        if (leaving(was_active, inside[i])) {
            const Action *action = &zones->zones[i].action;
            if (action->type != ACTION_MOVE) {
                uint8_t source = KEY_COUNT + base + i;
                if (mapping_config.version >= 10 && timed_action(action))
                    deactivate_action(&mapping_config, rt, action, &rt->events, source);
                else
                    release_macro_action(rt, action);
            }
            *active &= ~(1u << i);
        }
    }
    for (uint8_t i = 0; i < zones->count; ++i) {
        bool was_active = stick_active(active, i);
        if (entering(was_active, inside[i])) {
            const Action *action = &zones->zones[i].action;
            if (action->type != ACTION_MOVE) {
                uint8_t source = KEY_COUNT + base + i;
                if (mapping_config.version >= 10 && timed_action(action))
                    activate_action(&mapping_config, rt, action, &rt->events, source, 0, 0);
                else
                    press_macro_action(rt, action);
            }
            if (!active)
                continue;
            *active |= 1u << i;
        }
    }

    MappingResult *out = &rt->result;
    if (moving) {
        out->analog.move_x = clip_movement(dx);
        out->analog.move_y = clip_movement(dy);
        out->has_analog = true;
    } else if (was_moving) {
        out->analog.move_x = 0;
        out->analog.move_y = 0;
        rt->mouse_x = 0;
        rt->mouse_y = 0;
        if (out->analog.scroll || out->analog.motion[0] || out->analog.motion[1])
            return;
        if (out->force_left || out->force_right || out->force_lt || out->force_rt)
            return;
        out->has_analog = false;
    }
}
