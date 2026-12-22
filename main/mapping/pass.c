#include "mapping/pass.h"
#include "base/ram_code.h"
#include "mapping/activators.h"
#include "mapping/button_states.h"
#include "mapping/event_queue.h"
#include "mapping/layers.h"
#include "mapping/macros.h"
#include "mapping/merge.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "mapping/turbo.h"
#include "mapping/zones.h"
#include <stdbool.h>

RAM_CODE void sample_keys(MappingRuntime *rt, const MappingInput *input)
{
    uint32_t mask = button_mask(rt, input);
    uint32_t changed = rt->buttons ^ mask;
    rt->buttons = mask;
    rt->changed = changed;
    while (changed) {
        unsigned i = __builtin_ctz(changed);
        rt->keys[i].down = (mask >> i) & 1;
        changed &= changed - 1;
    }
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

static bool macros_active(const MappingRuntime *rt)
{
    for (uint8_t i = 0; i < MACRO_PLAYERS; ++i) {
        const MacroPlayer *player = &rt->players[i];
        if (player->active || player->stopping)
            return true;
    }
    return false;
}

static bool timers_running(const MappingRuntime *rt)
{
    return macros_active(rt) || rt->turbo[0].phase || rt->turbo[1].phase;
}

static PassWork find_work(const MappingRuntime *rt, const MappingLayer *layer)
{
    PassWork work = {0};
    bool timed = layer->features & (FEATURE_TURBO | FEATURE_MACROS);

    work.shifted = layer->id && layer->mode && layer->shift_key < KEY_COUNT;
    if (work.shifted || layer->enabled.keys)
        work.keys = rt->buttons || rt->pending || rt->changed;
    work.zones = layer->features & (FEATURE_TRIGGERS | FEATURE_STICKS);
    work.queued = rt->events.count;
    if (timed)
        work.timers = timers_running(rt);
    return work;
}

static bool needs_action_pass(const PassWork *work)
{
    return work->zones || work->keys || work->queued || work->shifted || work->timers;
}

/* The layer has just changed: evaluate the held keys again under the new
 * bindings. The events that asked for the change are dropped so that they
 * cannot switch a second time. */
static void rebind_held_keys(MappingRuntime *rt, const MappingConfig *config,
                             const MappingLayer *layer, const MappingInput *input, FrameResult *out,
                             uint16_t elapsed)
{
    clear_events(&rt->events);
    sample_keys(rt, input);
    update_buttons(rt, config, layer, rt->time);
    execute_mappings(rt, config, layer, input, elapsed);
    clear_layer_events(&rt->events);
    run_events(rt, config, layer, out, elapsed);
}

/* The action stages of one sample, in the order they depend on each other.
 * engine_step() runs the key sampling and the curves before this and the tilt
 * mapping after it. */
void process_actions(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer,
                     const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    PassWork work = find_work(rt, layer);

    if (needs_action_pass(&work)) {
        /* Sources: key edges and gestures, then the trigger and stick zones. */
        if (work.keys)
            update_buttons(rt, config, layer, rt->time);
        if (work.zones)
            update_zones(rt, config, layer, input, out, elapsed);

        /* Bindings: the key states queue their actions as events. */
        if (work.keys)
            execute_mappings(rt, config, layer, input, elapsed);

        /* Events. Version 10 also delivers events created by this sample. */
        if (work.queued || (config->version >= 10 && rt->events.count))
            run_events(rt, config, layer, out, elapsed);

        /* Layer switch, before the timers so that they tick under the new bindings. */
        bool changed = false;
        if (work.queued || work.shifted)
            changed = switch_layer(rt, config, layer, out);
        if (changed)
            rebind_held_keys(rt, config, layer, input, out, elapsed);

        /* Timers. Version 10 also ticks a macro or turbo started by this sample. */
        if (work.timers || (config->version >= 10 && timers_running(rt))) {
            run_macros(rt, layer, elapsed);
            run_turbo(rt, elapsed);
        }
    }

    /* Suppress the axes that zones or the tilt mouse have taken over, then
     * merge the held actions into the frame. */
    mask_axes(layer, out);
    merge_actions(rt, layer, out);
}
