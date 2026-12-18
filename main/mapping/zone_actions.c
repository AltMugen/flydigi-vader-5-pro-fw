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
