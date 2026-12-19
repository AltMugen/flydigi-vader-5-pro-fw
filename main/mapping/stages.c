#include "motion.h"
#include "zones.h"
#include <stdbool.h>

void merge_actions(MappingRuntime *rt, MappingResult *out);

void sample_keys(const MappingInput *input)
{
    uint32_t mask = button_mask(input);
    uint32_t changed = runtime.buttons ^ mask;
    runtime.buttons = mask;
    runtime.changed = changed;
    while (changed) {
        unsigned i = __builtin_ctz(changed);
        runtime.keys[i].down = (mask >> i) & 1;
        changed &= changed - 1;
    }
}

void apply_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    process_curves(input, out, elapsed);
}

/* Branch hints preserve the layout of the three input paths in 7.2.2.8. */
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, p)

static inline void poll_buttons(bool keys)
{
    profile_begin(10);
    if (!EXPECT(keys, 0.10)) {
        profile_end(10);
        return;
    }
    update_buttons(&mapping_config, &runtime, runtime.time);
    profile_end(10);
}

static inline void poll_sources(const MappingInput *input, MappingResult *out,
                                uint16_t elapsed, bool keys, bool zones)
{
    profile_begin(19);
    poll_buttons(keys);
    profile_begin(11);
    if (zones)
        update_zones(&mapping_config, &runtime, input, out, elapsed);
    profile_end(11);
    profile_end(19);
}

static inline bool macros_active(void)
{
    for (uint8_t i = 0; i < 4; ++i) {
        const MacroPlayer *player = &runtime.players[i];
        if (player->active || player->stopping)
            return true;
    }
    return false;
}

void process_actions(const MappingInput *input, MappingResult *out, uint16_t elapsed)
{
    profile_begin(22);
    uint8_t features = layer.features;
    bool has_keys = layer.enabled.keys;
    bool timed = features & (FEATURE_TURBO | FEATURE_MACROS);
    bool modifier = false;
    if (layer.id && layer.mode && layer.shift_key < KEY_COUNT)
        modifier = true;
    uint8_t keys = 0;
    if (modifier || has_keys)
        keys = runtime.buttons || runtime.pending || runtime.changed;
    uint8_t queued = runtime.events.count;
    bool timers = false;
    if (timed)
        timers = macros_active() || runtime.turbo[0].phase || runtime.turbo[1].phase;
    profile_end(22);

    bool zones = features & (FEATURE_TRIGGERS | FEATURE_STICKS);
    if (EXPECT(zones, 0.47) || EXPECT(keys, 0.47) || queued || modifier || timers) {
        /* Specialize the keys-only path without skipping the timing hooks. */
        if (!EXPECT(zones, 0.50) && keys)
            poll_sources(input, out, elapsed, true, false);
        else
            poll_sources(input, out, elapsed, keys, zones);

        profile_begin(20);
        profile_begin(12);
        if (keys)
            execute_mappings(&mapping_config, &runtime, input, &runtime.events, elapsed);
        profile_end(12);

        /* Version 10 also delivers events created by this sample. */
        profile_begin(13);
        if (queued || (mapping_config.version >= 10 && EXPECT(runtime.events.count, 0.40)))
            run_events(&runtime.events, &runtime, out, elapsed);
        profile_end(13);

        profile_begin(14);
        int changed = 0;
        if (queued || EXPECT(modifier, 0.05))
            changed = switch_layer(&mapping_config, &runtime, &runtime.events, input, out);
        profile_end(14);

        /* Re-evaluate held keys using the new bindings before ticking timers. */
        if (EXPECT(changed, 0.25)) {
            clear_events(&runtime.events);
            sample_keys(input);
            update_buttons(&mapping_config, &runtime, runtime.time);
            execute_mappings(&mapping_config, &runtime, input, &runtime.events, elapsed);
            clear_layer_events(&runtime.events);
            run_events(&runtime.events, &runtime, out, elapsed);
        }

        profile_begin(4);
        if (EXPECT(timers, 0.11) ||
            (mapping_config.version >= 10 &&
             (macros_active() || EXPECT(runtime.turbo[1].phase || runtime.turbo[0].phase, 0.05)))) {
            run_macros(&mapping_config, &runtime, out, elapsed);
            run_turbo(&runtime, elapsed);
        }
        profile_end(4);
        profile_end(20);
    }

    profile_begin(21);
    mask_axes(out);
    merge_actions(&runtime, out);
    profile_end(21);
}
