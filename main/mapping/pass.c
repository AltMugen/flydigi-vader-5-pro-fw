#include "mapping/pass.h"
#include "mapping/activators.h"
#include "mapping/buttons.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/events.h"
#include "mapping/layers.h"
#include "mapping/macros.h"
#include "mapping/merge.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "mapping/turbo.h"
#include "mapping/zones.h"
#include <stdbool.h>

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

static inline void poll_sources(const MappingInput *input, MappingResult *out, uint16_t elapsed,
                                bool keys, bool zones)
{
    if (keys)
        update_buttons(&mapping_config, &runtime, runtime.time);
    if (zones)
        update_zones(&mapping_config, &runtime, input, out, elapsed);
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

    bool zones = features & (FEATURE_TRIGGERS | FEATURE_STICKS);
    if (zones || keys || queued || modifier || timers) {
        poll_sources(input, out, elapsed, keys, zones);

        if (keys)
            execute_mappings(&mapping_config, &runtime, input, &runtime.events, elapsed);

        /* Version 10 also delivers events created by this sample. */
        if (queued || (mapping_config.version >= 10 && runtime.events.count))
            run_events(&runtime.events, &runtime, out, elapsed);

        int changed = 0;
        if (queued || modifier)
            changed = switch_layer(&mapping_config, &runtime, &runtime.events, input, out);

        /* Re-evaluate held keys using the new bindings before ticking timers. */
        if (changed) {
            clear_events(&runtime.events);
            sample_keys(input);
            update_buttons(&mapping_config, &runtime, runtime.time);
            execute_mappings(&mapping_config, &runtime, input, &runtime.events, elapsed);
            clear_layer_events(&runtime.events);
            run_events(&runtime.events, &runtime, out, elapsed);
        }

        if (timers || (mapping_config.version >= 10 &&
                       (macros_active() || runtime.turbo[1].phase || runtime.turbo[0].phase))) {
            run_macros(&mapping_config, &runtime, out, elapsed);
            run_turbo(&runtime, elapsed);
        }
    }

    mask_axes(out);
    merge_actions(&runtime, out);
}
