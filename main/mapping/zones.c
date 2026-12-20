#include "mapping/zones.h"
#include "mapping/activation.h"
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

/* Triggers are on the 10-bit scale of FrameResult, the stick radius is 0..255. */
enum {
    TRIGGER_MAX = 1023,
    TRIGGER_REST = 24,   /* below this a trigger with no zone active is skipped */
    TRIGGER_MARGIN = 20, /* hysteresis of the filtered trigger value */
    RADIUS_MAX = 255,
    RADIUS_MARGIN = 5 /* hysteresis of the filtered stick radius */
};

static inline bool needs_trigger(uint16_t value, const uint8_t *active)
{
    /* Even a fully released trigger can still owe a release event. */
    if (value < TRIGGER_REST && !*active)
        return false;
    return true;
}

/* Up, down, left, right, then the four diagonals in eight-way mode. The
 * angles are kept from the factory image, unused: in_sector() only checks that
 * a row exists and decides by slope. */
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

static inline bool timed_action(const Action *action)
{
    return action->type == ACTION_MACRO || action->type == ACTION_TURBO;
}

/* A zone acts like a held key. Version 10 counts it as an owner of the macro
 * or turbo it starts; older mappings press and release the action directly. */
static void zone_enter(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                       uint8_t source)
{
    if (config->version >= 10 && timed_action(action))
        activate_action(rt, config, action, source, false, 0);
    else
        press_macro_action(rt, action);
}

static void zone_leave(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                       uint8_t source)
{
    if (config->version >= 10 && timed_action(action))
        deactivate_action(rt, config, action, source);
    else
        release_macro_action(rt, action);
}

/* One trigger: filter its value, then leave and enter the zones it has moved
 * between. Bit i of the side's trigger_active says zone i is held. */
static void update_trigger_zones(MappingRuntime *rt, const MappingConfig *config,
                                 const TriggerZones *zones, Side side, uint16_t value)
{
    unsigned owner = side == LEFT ? OWNER_LEFT_TRIGGER : OWNER_RIGHT_TRIGGER;
    uint16_t *previous = &rt->zones.triggers[side];
    uint8_t *active = &rt->zones.trigger_active[side];
    uint16_t filtered = zone_threshold(value, *previous, TRIGGER_MARGIN, TRIGGER_MAX);
    *previous = filtered;

    bool inside[XMUL_MAX_TRIGGER_ZONES];
    for (unsigned i = 0; i < zones->count; ++i) {
        uint16_t low = expand_trigger(zones->zones[i].low);
        uint16_t high = expand_trigger(zones->zones[i].high);
        inside[i] = filtered >= low && filtered <= high;
    }

    /* Release old zones before applying new actions on the same button. */
    for (unsigned i = 0; i < zones->count; ++i) {
        bool was_active = *active & (1u << i);
        if (was_active && !inside[i]) {
            zone_leave(rt, config, &zones->zones[i].action, owner + i);
            *active &= ~(1u << i);
        }
    }
    for (unsigned i = 0; i < zones->count; ++i) {
        bool was_active = *active & (1u << i);
        if (!was_active && inside[i]) {
            zone_enter(rt, config, &zones->zones[i].action, owner + i);
            *active |= 1u << i;
        }
    }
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

/* Let go of the pointer. Scrolling, rumble and forced axes share its
 * has_analog flag, so the flag stays while any of them is in use. */
static void stop_movement(MappingRuntime *rt)
{
    HeldOutputs *out = &rt->outputs;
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

/* The zones that move the pointer act together: the movements of those the
 * stick is in are summed, and clipped to the mouse range only then. `active`
 * says which zones it was in before. */
static void move_pointer(MappingRuntime *rt, const StickZones *zones, uint16_t active,
                         const bool *inside)
{
    int16_t dx = 0, dy = 0;
    bool was_moving = false, moving = false;
    for (uint8_t i = 0; i < zones->count; ++i) {
        const Action *action = &zones->zones[i].action;
        if (action->type != ACTION_MOVE)
            continue;
        if (active & (1u << i))
            was_moving = true;
        if (inside[i]) {
            dx = (int16_t)(dx + action->x);
            dy = (int16_t)(dy + action->y);
            moving = true;
        }
    }
    if (moving) {
        rt->outputs.analog.move_x = clip_movement(dx);
        rt->outputs.analog.move_y = clip_movement(dy);
        rt->outputs.has_analog = true;
    } else if (was_moving) {
        stop_movement(rt);
    }
}

/* One stick: filter its radius, then leave and enter the zones it has moved
 * between. Bit i of the side's stick_active says zone i is held. The zones
 * that move the pointer are left to move_pointer(). */
static void update_stick_zones(MappingRuntime *rt, const MappingConfig *config,
                               const StickZones *zones, Side side, int16_t x, int16_t y)
{
    uint8_t owner = side == LEFT ? OWNER_LEFT_STICK : OWNER_RIGHT_STICK;
    uint16_t *previous = &rt->zones.sticks[side];
    uint16_t *active = &rt->zones.stick_active[side];
    uint8_t radius = zone_threshold(axis_ratio(x, y), *previous, RADIUS_MARGIN, RADIUS_MAX);
    *previous = radius;

    /* Adjacent sectors share their boundary. */
    bool inside[XMUL_STICK_ZONES];
    for (uint8_t i = 0; i < zones->count; ++i) {
        const StickZone *zone = &zones->zones[i];
        inside[i] = radial_match(zone, radius) && in_sector(x, y, zones->mode, zone->sector);
    }

    uint16_t was_active = *active;
    for (uint8_t i = 0; i < zones->count; ++i) {
        const Action *action = &zones->zones[i].action;
        if ((was_active & (1u << i)) && !inside[i]) {
            if (action->type != ACTION_MOVE)
                zone_leave(rt, config, action, owner + i);
            *active &= ~(1u << i);
        }
    }
    for (uint8_t i = 0; i < zones->count; ++i) {
        const Action *action = &zones->zones[i].action;
        if (!(was_active & (1u << i)) && inside[i]) {
            if (action->type != ACTION_MOVE)
                zone_enter(rt, config, action, owner + i);
            *active |= 1u << i;
        }
    }
    move_pointer(rt, zones, was_active, inside);
}

void update_zones(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                  const MappingInput *input, FrameResult *out, uint32_t elapsed)
{
    if (rt && out) {
        ZoneState *state = &rt->zones;
        /* Snapshot the axes before the first action can modify them. */
        uint16_t triggers[SIDES] = {out->lt, out->rt};
        int16_t sticks[STICK_AXES];
        memcpy(sticks, out->sticks, sizeof sticks);

        for (Side side = LEFT; side < SIDES; ++side) {
            const TriggerZones *zones = &layer->triggers[side];
            if (zones->enabled && zones->count &&
                needs_trigger(triggers[side], &state->trigger_active[side]))
                update_trigger_zones(rt, config, zones, side, triggers[side]);
        }
        for (Side side = LEFT; side < SIDES; ++side) {
            const StickZones *zones = &layer->sticks[side];
            if (zones->enabled && zones->count)
                update_stick_zones(rt, config, zones, side, sticks[2 * side], sticks[2 * side + 1]);
        }
    }
}
