#include "zones.h"
#include <stdbool.h>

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
    return value;
}

/* The branch hints keep the shared loop tails and the cold paths in their
 * 7.2.2.8 order. They aren't measurements of how often a zone fires. */
static inline bool stick_active(const uint16_t *active, uint8_t i)
{
    return __builtin_expect_with_probability(active != NULL, 1, 0.71) &&
           !__builtin_expect(!(*active & (1u << i)), 1);
}

static inline bool timed_action(const Action *action)
{
    return __builtin_expect(action->type == ACTION_MACRO || action->type == ACTION_TURBO, 0);
}

static inline bool leaving(bool previous, bool current)
{
    return previous && !current;
}

static inline bool entering(bool previous, bool current)
{
    return !previous && current;
}

void update_stick_zones(const StickZones *zones, int16_t x, int16_t y,
                        uint16_t *previous, MappingRuntime *rt, uint16_t *active)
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
                dx += zone->action.x;
                dy += zone->action.y;
                moving = true;
            }
        }
    }

    for (uint8_t i = 0; i < zones->count; ++i) {
        bool was_active = active && (*active & (1u << i));
        if (__builtin_expect_with_probability(leaving(was_active, inside[i]), 1, 0.21)) {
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
        if (__builtin_expect_with_probability(entering(was_active, inside[i]), 1, 0.17)) {
            const Action *action = &zones->zones[i].action;
            if (action->type != ACTION_MOVE) {
                uint8_t source = KEY_COUNT + base + i;
                if (mapping_config.version >= 10 && timed_action(action))
                    activate_action(&mapping_config, rt, action, &rt->events, source, 0, 0);
                else
                    press_macro_action(rt, action);
            }
            if (__builtin_expect(!active, 0))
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
        if (__builtin_expect(out->analog.scroll || out->analog.motion[0] || out->analog.motion[1], 0))
            return;
        if (__builtin_expect(out->force_left || out->force_right || out->force_lt || out->force_rt, 0))
            return;
        out->has_analog = false;
    }
}
