/* The order in which one sample passes through the engine, and when a stage
 * is left out. Every stage is replaced by one that notes its name. */
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/engine.h"
#include "mapping/macros.h"
#include "mapping/pass.h"
#include "base/util.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* The profile cache is linked but not used. */
uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    (void)index, (void)out, (void)capacity;
    return 0;
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    (void)index, (void)data, (void)size;
    return true;
}

static char calls[256];

static void note(const char *name)
{
    assert(strlen(calls) + strlen(name) + 2 <= sizeof calls);
    if (*calls)
        strcat(calls, " ");
    strcat(calls, name);
}

static void expect_calls(const char *expected)
{
    if (strcmp(calls, expected)) {
        printf("expected: %s\ngot:      %s\n", expected, calls);
        assert(!"stage order");
    }
    *calls = 0;
}

/* The parts of the engine under test: its own, which engine.c names only to
 * the loader, or those that check_action_stages() makes. */
static MappingRuntime *runtime;
static MappingConfig *config;
static MappingLayer *layer;
static MappingInput input;
static FrameResult frame;

/* What the stages answer. */
static unsigned loads;
static bool load_succeeds, tilt_in_use, layer_changes;

bool __wrap_load_mapping(MappingRuntime *rt, MappingConfig *live, MappingLayer *target,
                         const uint8_t *data, uint32_t size);
bool __wrap_load_mapping(MappingRuntime *rt, MappingConfig *live, MappingLayer *target,
                         const uint8_t *data, uint32_t size)
{
    assert(!loads || (rt == runtime && live == config && target == layer));
    assert(data == (const uint8_t *)&input && size == 24);
    runtime = rt;
    config = live;
    layer = target;
    ++loads;
    return load_succeeds;
}

static MappingLayer *cleared;

void __wrap_clear_layer(MappingLayer *target);
void __wrap_clear_layer(MappingLayer *target)
{
    cleared = target;
    note("layer");
}

void __wrap_curves_init(void);
void __wrap_curves_init(void)
{
    note("curves");
}

void __real_sample_keys(MappingRuntime *rt, const MappingInput *sample);
void __wrap_sample_keys(MappingRuntime *rt, const MappingInput *sample);
void __wrap_sample_keys(MappingRuntime *rt, const MappingInput *sample)
{
    assert(rt == runtime && sample == &input);
    note("keys");
}

void __wrap_process_curves(MappingRuntime *rt, const MappingInput *sample, FrameResult *out);
void __wrap_process_curves(MappingRuntime *rt, const MappingInput *sample, FrameResult *out)
{
    assert(rt == runtime && sample == &input && out == &frame);
    note("curves");
}

void __real_process_actions(MappingRuntime *rt, const MappingConfig *live, MappingLayer *target,
                            const MappingInput *sample, FrameResult *out, uint16_t elapsed);
void __wrap_process_actions(MappingRuntime *rt, const MappingConfig *live, MappingLayer *target,
                            const MappingInput *sample, FrameResult *out, uint16_t elapsed);
void __wrap_process_actions(MappingRuntime *rt, const MappingConfig *live, MappingLayer *target,
                            const MappingInput *sample, FrameResult *out, uint16_t elapsed)
{
    assert(rt == runtime && live == config && target == layer);
    assert(sample == &input && out == &frame && elapsed == 17);
    note("actions");
}

void __wrap_tilt_apply(MappingRuntime *rt, const MappingInput *sample, FrameResult *out,
                       uint32_t elapsed);
void __wrap_tilt_apply(MappingRuntime *rt, const MappingInput *sample, FrameResult *out,
                       uint32_t elapsed)
{
    assert(rt == runtime && sample == &input && out == &frame && elapsed == 17);
    note("tilt");
}

bool __wrap_tilt_mapped(void);
bool __wrap_tilt_mapped(void)
{
    return tilt_in_use;
}

void __wrap_update_zones(MappingRuntime *rt, const MappingConfig *live, const MappingLayer *target,
                         const MappingInput *sample, FrameResult *out, uint32_t elapsed);
void __wrap_update_zones(MappingRuntime *rt, const MappingConfig *live, const MappingLayer *target,
                         const MappingInput *sample, FrameResult *out, uint32_t elapsed)
{
    assert(rt == runtime && live == config && target == layer);
    assert(sample == &input && out == &frame && elapsed == 17);
    note("zones");
    /* A zone can both enqueue an event and start a macro on this tick. */
    rt->events.count = 1;
    rt->players[0].active = PLAYER_START;
}

bool __wrap_switch_layer(MappingRuntime *rt, const MappingConfig *live, MappingLayer *target,
                         FrameResult *out);
bool __wrap_switch_layer(MappingRuntime *rt, const MappingConfig *live, MappingLayer *target,
                         FrameResult *out)
{
    (void)rt, (void)live, (void)target, (void)out;
    note("switch");
    return layer_changes;
}

void __wrap_execute_mappings(MappingRuntime *rt, const MappingConfig *live,
                             const MappingLayer *target, const MappingInput *sample,
                             uint16_t elapsed);
void __wrap_execute_mappings(MappingRuntime *rt, const MappingConfig *live,
                             const MappingLayer *target, const MappingInput *sample,
                             uint16_t elapsed)
{
    (void)live, (void)target, (void)sample, (void)elapsed;
    note("bindings");
    /* Replaying a held button in the new layer can start turbo. */
    if (strstr(calls, "clear"))
        rt->turbo[1].phase = TURBO_DOWN;
}

bool __wrap_update_buttons(MappingRuntime *rt, const MappingConfig *live,
                           const MappingLayer *target, uint32_t time);
bool __wrap_update_buttons(MappingRuntime *rt, const MappingConfig *live,
                           const MappingLayer *target, uint32_t time)
{
    (void)rt, (void)live, (void)target, (void)time;
    note("buttons");
    return false;
}

void __wrap_run_events(MappingRuntime *rt, const MappingConfig *live, const MappingLayer *target,
                       FrameResult *out, uint32_t elapsed);
void __wrap_run_events(MappingRuntime *rt, const MappingConfig *live, const MappingLayer *target,
                       FrameResult *out, uint32_t elapsed)
{
    (void)rt, (void)live, (void)target, (void)out, (void)elapsed;
    note("events");
}

/* Also called by the engine's own reset, which is why this one works. */
void __wrap_clear_events(ActionQueue *queue);
void __wrap_clear_events(ActionQueue *queue)
{
    queue->count = 0;
    if (runtime && queue == &runtime->events)
        note("clear");
}

void __wrap_clear_layer_events(ActionQueue *queue);
void __wrap_clear_layer_events(ActionQueue *queue)
{
    (void)queue;
    note("filter");
}

void __real_run_macros(MappingRuntime *rt, const MappingLayer *target, uint32_t elapsed);
void __wrap_run_macros(MappingRuntime *rt, const MappingLayer *target, uint32_t elapsed);
void __wrap_run_macros(MappingRuntime *rt, const MappingLayer *target, uint32_t elapsed)
{
    (void)rt, (void)target, (void)elapsed;
    note("macros");
}

void __wrap_run_turbo(MappingRuntime *rt, uint32_t elapsed);
void __wrap_run_turbo(MappingRuntime *rt, uint32_t elapsed)
{
    (void)rt, (void)elapsed;
    note("turbo");
}

void __wrap_mask_axes(const MappingLayer *target, FrameResult *out);
void __wrap_mask_axes(const MappingLayer *target, FrameResult *out)
{
    (void)target, (void)out;
    note("mask");
}

void __wrap_merge_actions(MappingRuntime *rt, const MappingLayer *target, FrameResult *out);
void __wrap_merge_actions(MappingRuntime *rt, const MappingLayer *target, FrameResult *out)
{
    (void)rt, (void)target, (void)out;
    note("merge");
}

static void check_start(void)
{
    const uint8_t *data = (const uint8_t *)&input;
    load_succeeds = true;
    assert(engine_step(&input, &frame, 1) == MAPPING_NOT_READY);
    assert(engine_load(data, 24) == MAPPING_NOT_READY && !loads);

    /* A second initialization does nothing. */
    engine_init();
    engine_init();
    expect_calls("layer curves");
    assert(engine_load(data, 24) == MAPPING_OK && loads == 1 && cleared == layer);
    assert(engine_step(&input, &frame, 0) == MAPPING_NO_TIME);
    assert(engine_load(data, 0) == MAPPING_EMPTY && loads == 1);
    load_succeeds = false;
    assert(engine_load(data, 24) == MAPPING_REFUSED && loads == 2);

    /* A reset starts over. */
    runtime->time = UINT32_MAX;
    config->version = 10;
    engine_reset();
    expect_calls("clear layer curves");
    assert(!runtime->time);
    assert(config->version == 5 && config->double_ms == 200 && config->layer_count == 1);

    static const uint32_t samples[] = {0x123, 0x45000, 0x45001, 0};
    for (unsigned i = 0; i < ARRAY_SIZE(samples); ++i) {
        input.buttons = samples[i];
        uint32_t before = runtime->buttons;
        __real_sample_keys(runtime, &input);
        assert(runtime->buttons == samples[i] && runtime->changed == (before ^ samples[i]));
        for (unsigned key = 0; key < KEY_COUNT; ++key)
            assert(runtime->keys[key].down == (samples[i] >> key & 1));
    }
    runtime->buttons = runtime->changed = 0;
    puts("Mapping initialization, load status and input sampling passed");
}

static unsigned ticks;

static void engine_tick(bool active)
{
    static const FrameResult empty;
    memset(&frame, 0xcc, sizeof frame);
    assert(engine_step(&input, &frame, 17) == MAPPING_OK);
    ++ticks;
    if (!active)
        assert(!memcmp(&frame, &empty, sizeof empty));
    expect_calls(active ? "keys curves actions tilt" : "");
}

/* The engine runs a full pass while `field` is set. */
#define WAKES(field)                                                                               \
    do {                                                                                           \
        (field) = 1;                                                                               \
        engine_tick(true);                                                                         \
        (field) = 0;                                                                               \
    } while (0)

static void check_idle(void)
{
    input = (MappingInput){0};
    runtime->time = 0xfffffff8;
    engine_tick(false);

    /* Accelerometer samples alone do not wake the engine. */
    static uint8_t *const bytes = (uint8_t *)&input;
    for (size_t at = 0; at < sizeof input; ++at) {
        size_t accel = offsetof(MappingInput, accel);
        bytes[at] = 1;
        engine_tick(at < accel || at >= accel + sizeof input.accel);
        bytes[at] = 0;
    }
    /* The clock counts skipped frames too, and wraps. */
    assert(runtime->time == ticks * 17 - 8);

    for (unsigned key = 0; key < KEY_COUNT; ++key) {
        WAKES(runtime->keys[key].gesture);
        WAKES(runtime->keys[key].edge);
        WAKES(runtime->keys[key].down);
        WAKES(runtime->keys[key].latched);
        WAKES(runtime->holds[key]);
    }
    for (unsigned i = 0; i < MACRO_PLAYERS; ++i) {
        WAKES(runtime->players[i].active);
        WAKES(runtime->players[i].stopping);
    }
    for (unsigned i = 0; i < ARRAY_SIZE(runtime->turbo); ++i)
        WAKES(runtime->turbo[i].phase);
    WAKES(runtime->events.count);
    HeldOutputs *held = &runtime->outputs;
    WAKES(held->has_keyboard);
    WAKES(held->has_mouse);
    WAKES(held->has_media);
    WAKES(held->has_analog);
    WAKES(held->has_feedback);
    WAKES(held->force_left);
    WAKES(held->force_right);
    WAKES(held->force_lt);
    WAKES(held->force_rt);
    WAKES(tilt_in_use);
    engine_tick(false);
    puts("Mapping idle frames, held keys, macros, pending output and clock wrap passed");
}

/* A macro that is let go before its last step plays or stops as its mode
 * says, and then the engine skips frames again. */
static void check_stopped_macro(void)
{
    enum { ONCE, REPEAT, FINISH_REPEAT, HOLD, MODES };
    static const uint16_t lengths[] = {0, 30};
    for (unsigned mode = ONCE; mode < MODES; ++mode) {
        for (unsigned i = 0; i < ARRAY_SIZE(lengths); ++i) {
            Macro *macro = &layer->macros[0];
            *macro = (Macro){.id = 7, .mode = mode, .count = 2};
            macro->steps[0] = (MacroStep){.action = {.type = ACTION_BUTTON, .code = PAD_X}};
            macro->steps[1] = (MacroStep){1, {.type = ACTION_BUTTON, .code = PAD_X}, lengths[i]};
            layer->macro_index[0] = macro;
            layer->macro_count = 1;

            start_macro(runtime, config, layer, 7, 0);
            __real_run_macros(runtime, layer, 10);
            assert(runtime->players[0].active);
            engine_tick(true);
            stop_macro(runtime, layer, 7);
            engine_tick(mode == ONCE || mode == FINISH_REPEAT);
            __real_run_macros(runtime, layer, 30);
            assert(!runtime->players[0].active);
            engine_tick(false);
        }
    }
    layer->macro_index[0] = NULL;
    layer->macro_count = 0;
    puts("Mapping idle frames after a stopped macro of each mode passed");
}

/* One pass over a runtime that is zero apart from what `set` points at, in a
 * layer that is not the base one. Both ends of the sample always run. */
typedef struct {
    unsigned version, features;
    bool modifier; /* the layer is on for as long as its key says */
} Pass;

static MappingRuntime stage_runtime;
static MappingConfig stage_config;
static MappingLayer stage_layer;

static void stage_tick(const char *stages, Pass pass)
{
    runtime = &stage_runtime;
    config = &stage_config;
    layer = &stage_layer;
    config->version = pass.version ? pass.version : 9;
    layer->id = 1;
    layer->mode = pass.modifier;
    layer->features = pass.features;
    __real_process_actions(runtime, config, layer, &input, &frame, 17);
    char expected[sizeof calls];
    snprintf(expected, sizeof expected, "%s%smask merge", stages, *stages ? " " : "");
    expect_calls(expected);
}

/* The stages of a pass that finds one field of the runtime set. */
#define STAGES(field, stages, ...)                                                                 \
    do {                                                                                           \
        memset(&stage_runtime, 0, sizeof stage_runtime);                                           \
        stage_runtime.field = 1;                                                                   \
        stage_tick(stages, (Pass){__VA_ARGS__});                                                   \
    } while (0)

/* The same with nothing set but the clock. */
#define IDLE_STAGES(stages, ...) STAGES(time, stages, __VA_ARGS__)

static void check_action_stages(void)
{
    enum { TIMED = FEATURE_TURBO | FEATURE_MACROS };
    input = (MappingInput){.buttons = 1 << PAD_X};
    layer_changes = false;
    IDLE_STAGES("", 0);
    IDLE_STAGES("", .features = FEATURE_KEYS);
    STAGES(events.count, "events switch", 0);
    STAGES(buttons, "buttons bindings", .features = FEATURE_KEYS);
    STAGES(changed, "buttons bindings", .features = FEATURE_KEYS);
    STAGES(pending, "buttons bindings", .features = FEATURE_KEYS);

    static const uint8_t zones[] = {FEATURE_TRIGGERS, FEATURE_STICKS};
    for (unsigned i = 0; i < ARRAY_SIZE(zones); ++i) {
        IDLE_STAGES("zones", .features = zones[i]);
        IDLE_STAGES("zones events macros turbo", .version = 10, .features = zones[i]);
        STAGES(buttons, "buttons zones bindings", .features = zones[i] | FEATURE_KEYS);
    }

    /* The timers of a layer that has neither macros nor turbo do not run. */
    STAGES(players[0].active, "", 0);
    STAGES(players[0].stopping, "", 0);
    STAGES(players[3].active, "", 0);
    STAGES(players[3].stopping, "", 0);
    STAGES(turbo[0].phase, "", 0);
    STAGES(turbo[1].phase, "", 0);
    STAGES(players[0].active, "macros turbo", .features = TIMED);
    STAGES(players[0].stopping, "macros turbo", .features = TIMED);
    STAGES(players[3].active, "macros turbo", .features = TIMED);
    STAGES(players[3].stopping, "macros turbo", .features = TIMED);
    STAGES(turbo[0].phase, "macros turbo", .features = TIMED);
    STAGES(turbo[1].phase, "macros turbo", .features = TIMED);
    STAGES(buttons, "buttons bindings switch", .modifier = true);

    /* After a change the held keys are read again under the new bindings. */
#define REPLAY "switch clear buttons bindings filter events"
    layer_changes = true;
    IDLE_STAGES(REPLAY, .modifier = true);
    assert(stage_runtime.keys[PAD_X].down);
    IDLE_STAGES(REPLAY " macros turbo", .modifier = true, .version = 10);
    STAGES(buttons, "buttons zones bindings " REPLAY, .modifier = true,
           .features = FEATURE_KEYS | FEATURE_TRIGGERS);
    STAGES(buttons, "buttons zones bindings events " REPLAY " macros turbo", .modifier = true,
           .features = FEATURE_KEYS | FEATURE_TRIGGERS, .version = 10);
    puts("Mapping stage order, same-tick zone effects, timer gating and layer replay passed");
}

int main(void)
{
    check_start();
    check_idle();
    check_stopped_macro();
    check_action_stages();
    return 0;
}
