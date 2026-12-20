#include "mapping/pass.h"
#include "mapping/activators.h"
#include "mapping/button_states.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/event_queue.h"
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
    uint32_t mask = button_mask(&runtime, input);
    uint32_t changed = runtime.buttons ^ mask;
    runtime.buttons = mask;
    runtime.changed = changed;
    while (changed) {
        unsigned i = __builtin_ctz(changed);
        runtime.keys[i].down = (mask >> i) & 1;
        changed &= changed - 1;
    }
}

void apply_curves(const MappingInput *input, FrameResult *out, uint32_t elapsed)
{
    process_curves(input, out, elapsed);
}

/* What one sample has to look at. Each flag opens one or more stages of
 * process_actions(), so an idle controller costs only the merge. */
typedef struct {
    bool keys;    /* a bound key is down, has just changed or is in mid-gesture */
    bool zones;   /* the layer binds trigger or stick zones */
    bool shifted; /* a shift or toggle layer is on and watches the key that leaves it */
    bool queued;  /* events were waiting before this sample */
    bool timers;  /* a macro or a turbo is running */
} PassWork;

static bool macros_active(void)
{
    for (uint8_t i = 0; i < 4; ++i) {
        const MacroPlayer *player = &runtime.players[i];
        if (player->active || player->stopping)
            return true;
    }
    return false;
}

static bool timers_running(void)
{
    return macros_active() || runtime.turbo[0].phase || runtime.turbo[1].phase;
}

static PassWork find_work(void)
{
    PassWork work = {0};
    bool timed = layer.features & (FEATURE_TURBO | FEATURE_MACROS);

    work.shifted = layer.id && layer.mode && layer.shift_key < KEY_COUNT;
    if (work.shifted || layer.enabled.keys)
        work.keys = runtime.buttons || runtime.pending || runtime.changed;
    work.zones = layer.features & (FEATURE_TRIGGERS | FEATURE_STICKS);
    work.queued = runtime.events.count;
    if (timed)
        work.timers = timers_running();
    return work;
}

static bool needs_action_pass(const PassWork *work)
{
    return work->zones || work->keys || work->queued || work->shifted || work->timers;
}

/* The layer has just changed: evaluate the held keys again under the new
 * bindings. The events that asked for the change are dropped so that they
 * cannot switch a second time. */
static void rebind_held_keys(const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    clear_events(&runtime.events);
    sample_keys(input);
    update_buttons(&runtime, &mapping_config, &layer, runtime.time);
    execute_mappings(&runtime, &mapping_config, &layer, input, elapsed);
    clear_layer_events(&runtime.events);
    run_events(&runtime, &mapping_config, &layer, out, elapsed);
}

/* The action stages of one sample, in the order they depend on each other.
 * engine_step() runs the key sampling and the curves before this and the tilt
 * mapping after it. */
void process_actions(const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    PassWork work = find_work();

    if (needs_action_pass(&work)) {
        /* Sources: key edges and gestures, then the trigger and stick zones. */
        if (work.keys)
            update_buttons(&runtime, &mapping_config, &layer, runtime.time);
        if (work.zones)
            update_zones(&runtime, &mapping_config, &layer, input, out, elapsed);

        /* Bindings: the key states queue their actions as events. */
        if (work.keys)
            execute_mappings(&runtime, &mapping_config, &layer, input, elapsed);

        /* Events. Version 10 also delivers events created by this sample. */
        if (work.queued || (mapping_config.version >= 10 && runtime.events.count))
            run_events(&runtime, &mapping_config, &layer, out, elapsed);

        /* Layer switch, before the timers so that they tick under the new bindings. */
        bool changed = false;
        if (work.queued || work.shifted)
            changed = switch_layer(&runtime, &mapping_config, input, out);
        if (changed)
            rebind_held_keys(input, out, elapsed);

        /* Timers. Version 10 also ticks a macro or turbo started by this sample. */
        if (work.timers || (mapping_config.version >= 10 && timers_running())) {
            run_macros(&runtime, &mapping_config, &layer, out, elapsed);
            run_turbo(&runtime, elapsed);
        }
    }

    /* Suppress the axes that zones or the tilt mouse have taken over, then
     * merge the held actions into the frame. */
    mask_axes(out);
    merge_actions(&runtime, &layer, out);
}
