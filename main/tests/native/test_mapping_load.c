/* Loading a stored profile into the engine: the configuration, the layer
 * expanded from the blob and its index, the refusal of damaged blobs, and the
 * change from one layer to another. */
#include "mapping/config.h"
#include "mapping/curve_profile.h"
#include "mapping/event_queue.h"
#include "mapping/layer_index.h"
#include "mapping/layers.h"
#include "mapping/runtime.h"
#include "mapping/validate.h"
#include "base/util.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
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

static MappingRuntime runtime;
static MappingConfig config;
static MappingLayer layer;

/* The blob being loaded. It sits in a heap block of its exact size, which is
 * gone after the load, so the sanitizers stop the test on any access outside
 * it or later. */
static uint8_t *block;

/* The curves have a test of their own; here they load or do not. */
static struct {
    unsigned calls;
    bool succeeds;
    uint32_t offset, size;
} curves;

bool __wrap_load_curves(const uint8_t *data, uint32_t offset, uint32_t size);
bool __wrap_load_curves(const uint8_t *data, uint32_t offset, uint32_t size)
{
    assert(data == block);
    ++curves.calls;
    curves.offset = offset;
    curves.size = size;
    return curves.succeeds;
}

static unsigned resets;

void __wrap_reset_actions(MappingRuntime *rt, FrameResult *out, bool keep_down);
void __wrap_reset_actions(MappingRuntime *rt, FrameResult *out, bool keep_down)
{
    assert(rt == &runtime && !out && !keep_down);
    ++resets;
}

/* What switch_layer() asks the loader for. Layer 3 fails to load. */
static uint8_t selected[8];
static unsigned selections;

bool __wrap_select_layer(const MappingConfig *live, MappingLayer *target, uint8_t id);
bool __wrap_select_layer(const MappingConfig *live, MappingLayer *target, uint8_t id)
{
    assert(live == &config && target == &layer && selections < sizeof selected);
    selected[selections++] = id;
    return id != 3;
}

bool __real_select_layer(const MappingConfig *live, MappingLayer *target, uint8_t id);

typedef struct {
    uint8_t bytes[2048];
    unsigned size, width; /* the bytes of an action */
} Blob;

static void put(Blob *blob, const uint8_t *bytes, unsigned size)
{
    assert(blob->size + size <= sizeof blob->bytes);
    memcpy(blob->bytes + blob->size, bytes, size);
    blob->size += size;
}

#define PUT(blob, ...)                                                                             \
    do {                                                                                           \
        const uint8_t bytes_[] = {__VA_ARGS__};                                                    \
        put((blob), bytes_, sizeof bytes_);                                                        \
    } while (0)

static void put_zeros(Blob *blob, unsigned count)
{
    while (count--)
        PUT(blob, 0);
}

static Blob begin(unsigned version, unsigned layers)
{
    Blob blob = {.width = version < 8 ? 3 : 4};
    PUT(&blob, 'X', 'M', 'U', 'L', version, 0, 0, 0, 1, 'a', 'b', 'c');
    PUT(&blob, 310 & 255, 310 >> 8, 420 & 255, 420 >> 8, 'd', 'e', 'f', 'g');
    PUT(&blob, 0, 0, 0, 0, layers, 0, 0, 0);
    return blob;
}

static const uint8_t action_bytes[4] = {ACTION_KEY, 42, 3, 12};

static void put_action(Blob *blob)
{
    put(blob, action_bytes, blob->width);
}

static void put_layer(Blob *blob, unsigned id, unsigned activators, unsigned macros)
{
    PUT(blob, id, 0, activators, 0, macros, 0, 0, 0);
}

static void put_activator(Blob *blob, unsigned source, unsigned count)
{
    PUT(blob, source, count, 0, 0);
    while (count--) {
        PUT(blob, ON_LONG_PRESS);
        put_action(blob);
    }
}

static void put_macro(Blob *blob, unsigned count)
{
    PUT(blob, 3, 0, 4, 1, count, 0);
    while (count--) {
        PUT(blob, 1);
        put_action(blob);
        PUT(blob, 3, 2);
    }
}

/* Whether the action kept its bytes. A narrow one has zero for the last. */
static bool is_action(const Action *action, unsigned width)
{
    return action->type == ACTION_KEY && action->code == 42 && action->value == 3 &&
           action->extra == (width == 4 ? 12 : 0);
}

static bool load(const Blob *blob, unsigned size)
{
    block = malloc(size ? size : 1);
    assert(block);
    memcpy(block, blob->bytes, size);
    memset(&config, 0x5a, sizeof config);
    curves.calls = resets = 0;
    bool loaded = load_mapping(&runtime, &config, &layer, block, size);
    free(block);
    block = NULL;
    return loaded;
}

/* A refused blob leaves the configuration it was given alone. */
static void refuse(const Blob *blob, unsigned size)
{
    MappingConfig before;
    memset(&before, 0x5a, sizeof before);
    assert(!load(blob, size));
    assert(!memcmp(&config, &before, sizeof before) && !resets);
}

/* What an old version ends with: zones on nothing, and two bytes more. */
static void put_tail(Blob *blob, unsigned version)
{
    put_zeros(blob, (version >= 7 ? 4 : 0) + 2);
}

static void check_limits(unsigned version)
{
    Blob blob = begin(version, 5);
    refuse(&blob, blob.size);

    /* A count beyond what the expanded layer holds is refused, as in
     * version 10. */
    static const struct {
        uint8_t activators, bindings, macros, steps;
    } excess[] = {{1, 6, 0, 0}, {33, 1, 0, 0}, {0, 0, 17, 0}, {0, 0, 1, 33}};
    for (unsigned i = 0; i < ARRAY_SIZE(excess); ++i) {
        blob = begin(version, 1);
        put_layer(&blob, 0, excess[i].activators, excess[i].macros);
        for (unsigned n = 0; n < excess[i].activators; ++n)
            put_activator(&blob, 5, excess[i].bindings);
        for (unsigned n = 0; n < excess[i].macros; ++n)
            put_macro(&blob, excess[i].steps);
        put_tail(&blob, version);
        refuse(&blob, blob.size);
    }
    blob = begin(version, 1);
    put_layer(&blob, 0, 1, 1);
    put_activator(&blob, 23, 5);
    put_macro(&blob, 32);
    put_tail(&blob, version);
    assert(load(&blob, blob.size));

    /* An activator for a source past the last key is stepped over, as the
     * factory loader does, and the others load in their order. */
    static const uint8_t sources[] = {24, 25, 31, 32, 0xff};
    for (unsigned i = 0; i < ARRAY_SIZE(sources); ++i) {
        blob = begin(version, 1);
        put_layer(&blob, 0, 3, 0);
        put_activator(&blob, sources[i], 2);
        put_activator(&blob, 5, 1);
        put_activator(&blob, sources[i], 2);
        put_tail(&blob, version);
        assert(load(&blob, blob.size));
        assert(layer.activator_count == 1 && layer.mapped == 1u << 5);
        const Activator *key = &layer.activators[0];
        assert(key->source == 5 && key->count == 1 && key->bindings[0].when == ON_LONG_PRESS);
        assert(is_action(&key->bindings[0].action, blob.width));
    }
}

static void expect_first_layer(unsigned version, unsigned width)
{
    assert(!layer.id && !layer.mode && layer.activator_count == 1 && layer.macro_count == 1);
    assert(layer.mapped == 1u << 5 && layer.consumed == 1u << 5);
    const Activator *key = &layer.activators[0];
    assert(key->source == 5 && key->count == 2);
    for (unsigned i = 0; i < 2; ++i)
        assert(key->bindings[i].when == ON_LONG_PRESS &&
               is_action(&key->bindings[i].action, width));
    assert(!layer.activators[1].count);

    const Macro *macro = &layer.macros[0];
    assert(macro->id == 3 && !macro->mode && macro->interval == 0x104);
    assert(macro->count == 3 && !macro->flags && layer.macro_index[0] == macro);
    for (unsigned i = 0; i < 3; ++i)
        assert(macro->steps[i].event == 1 && macro->steps[i].time == 0x203 &&
               is_action(&macro->steps[i].action, width));

    KeyFeatures features = layer.keys[5];
    assert(features.gesture && features.long_press && features.consumed);
    assert(!features.hold && !features.edge && !features.toggle && !features.double_press);
    unsigned zones = version >= 7 ? FEATURE_TRIGGERS | FEATURE_STICKS : 0;
    assert(layer.features ==
           (FEATURE_KEYS | FEATURE_GESTURES | FEATURE_MACROS | FEATURE_OUTPUT | zones));
    assert(layer.actions == (BINDS_KEY | BINDS_MACRO));

    const TriggerZones *trigger = &layer.triggers[LEFT];
    const StickZones *stick = &layer.sticks[LEFT];
    assert(!layer.triggers[RIGHT].enabled && !layer.sticks[RIGHT].enabled);
    if (version < 7) {
        assert(!trigger->enabled && !stick->enabled);
        return;
    }
    assert(trigger->enabled && trigger->count == 3);
    for (unsigned i = 0; i < 3; ++i)
        assert(trigger->zones[i].low == 2 && trigger->zones[i].high == 10 &&
               is_action(&trigger->zones[i].action, width));
    assert(stick->enabled && !stick->mode && stick->count == 2);
    for (unsigned i = 0; i < 2; ++i)
        assert(stick->zones[i].low == 10 && stick->zones[i].high == 90 &&
               stick->zones[i].sector == 4 && is_action(&stick->zones[i].action, width));
    assert(!stick->zones[2].high);
}

static void check_version(unsigned version)
{
    Blob blob = begin(version, 2);
    put_layer(&blob, 0, 1, 1);
    put_activator(&blob, 5, 2);
    put_macro(&blob, 3);
    if (version >= 7) {
        PUT(&blob, 1, 3); /* three zones on the left trigger, none on the right */
        for (unsigned i = 0; i < 3; ++i) {
            PUT(&blob, 2, 10);
            put_action(&blob);
        }
        PUT(&blob, 0, 1, 0, 2); /* two on the left stick, in room for eight */
        for (unsigned i = 0; i < XMUL_STICK_ZONES; ++i) {
            PUT(&blob, 10, 90, 4);
            put_action(&blob);
        }
        PUT(&blob, 0);
    }
    unsigned second = blob.size;
    put_layer(&blob, 1, 0, 0);
    put_zeros(&blob, version >= 7 ? 4 : 0);
    unsigned end = blob.size;
    put_zeros(&blob, 2);

    for (unsigned size = 0; size < end; ++size)
        refuse(&blob, size);
    assert(load(&blob, blob.size) && resets == 1);
    assert(curves.calls == (version >= 6));
    if (curves.calls)
        assert(curves.offset == end && curves.size == end + 2);

    /* What the engine keeps of the header. The slot count, which must be 1,
     * the options, the hold time and the policy are not kept. */
    assert(config.version == version && config.double_ms == 420 && config.layer_count == 2);
    assert(config.size == end && !memcmp(config.blob, blob.bytes, end));
    assert(config.layers[0] == config.blob + XMUL_LAYERS);
    assert(config.layers[1] == config.blob + second);
    assert(!config.layers[2] && !config.layers[3]);
    expect_first_layer(version, blob.width);

    /* Loading a different layer must discard the expanded keys and macros. */
    static const Activator no_activator;
    static const Macro no_macro;
    assert(__real_select_layer(&config, &layer, 1));
    assert(layer.id == 1 && !layer.mode && !layer.activator_count && !layer.macro_count);
    assert(!layer.mapped && !layer.features && !layer.macro_index[0]);
    assert(!memcmp(&layer.activators[0], &no_activator, sizeof no_activator));
    assert(!memcmp(&layer.macros[0], &no_macro, sizeof no_macro));
    assert(!__real_select_layer(&config, &layer, 2) && layer.id == 1);
    assert(__real_select_layer(&config, &layer, 0));
    expect_first_layer(version, blob.width);

    /* A blob without layers has a base layer that binds nothing. */
    blob = begin(version, 0);
    assert(load(&blob, blob.size));
    assert(config.layer_count == 1 && config.size == XMUL_LAYERS);
    for (unsigned i = 0; i < XMUL_MAX_LAYERS; ++i)
        assert(!config.layers[i]);
    assert(!layer.activator_count && layer.shift_key == KEY_COUNT);
}

static void check_last_version(void)
{
    /* Version 10 requires a terminator and rejects a failed curve load. */
    Blob blob = begin(10, 1);
    put_layer(&blob, 0, 0, 0);
    put_zeros(&blob, 4);
    unsigned end = blob.size;
    curves.succeeds = false;
    refuse(&blob, end);
    assert(!curves.calls);
    PUT(&blob, END_MAPPING, 0);
    refuse(&blob, blob.size);
    assert(curves.calls == 1 && curves.offset == end && curves.size == end + 2);
    curves.succeeds = true;
    assert(load(&blob, blob.size) && resets == 1);

    /* The version is four bytes, and the high three must be zero in a blob
     * that is right in all else. */
    assert(check_config(blob.bytes, blob.size));
    for (unsigned at = 5; at < 8; ++at) {
        Blob other = blob;
        other.bytes[at] = 1;
        assert(!check_config(other.bytes, other.size));
    }
}

static void check_load(void)
{
    for (unsigned version = 5; version < 10; ++version) {
        check_limits(version);
        check_version(version);
    }
    check_last_version();

    /* The first look at a blob goes no further than the two times. */
    Blob blob = begin(5, 0);
    for (unsigned version = 0; version <= UINT8_MAX; ++version) {
        blob.bytes[4] = version;
        assert(check_config(blob.bytes, 16) == (version >= 5 && version < 10));
    }
    assert(!check_config(blob.bytes, 15));
    puts("XMUL layer switching, action widths, macros, zones and truncated records passed");
}

static void check_defaults(void)
{
    MappingLayer empty;
    memset(&empty, 0, sizeof empty);
    empty.shift_key = KEY_COUNT;
    memset(&layer, 0xff, sizeof layer);
    clear_layer(&layer);
    assert(!memcmp(&layer, &empty, sizeof empty));
}

static void check_modifiers(void)
{
    /* A pure shift, layer change or motion modifier must leave the source
     * visible. */
    static const Activator activators[] = {
        {1, 1, {{0, {.type = ACTION_SHIFT, .code = 0}}}},
        {2, 2, {{0, {.type = ACTION_LAYER, .code = 0}}, {0, {.type = ACTION_MOTION, .code = 0}}}},
        {5, 2, {{0, {.type = ACTION_SHIFT, .code = 0}}, {0, {.type = ACTION_BUTTON, .code = 0}}}},
        {6, 0, {{0}}},
        {23, 1, {{0, {.type = ACTION_TURBO, .code = 0}}}},
        {24, 1, {{0, {.type = ACTION_KEY, .code = 0}}}},
        {5, 1, {{0, {.type = ACTION_MOTION, .code = 0}}}},
    };
    static const struct {
        uint8_t count;
        uint32_t consumed;
    } cases[] = {{ARRAY_SIZE(activators), 1u << 5 | 1u << 23}, {3, 1u << 5}, {0, 0}};
    clear_layer(&layer);
    memcpy(layer.activators, activators, sizeof activators);
    for (unsigned i = 0; i < ARRAY_SIZE(cases); ++i) {
        memset(layer.keys, 0xff, sizeof layer.keys);
        layer.activator_count = cases[i].count;
        index_modifiers(&layer);
        assert(layer.consumed == cases[i].consumed);
        for (unsigned key = 0; key < KEY_COUNT; ++key) {
            KeyFeatures features = {.flags = 0xff};
            features.consumed = cases[i].consumed >> key & 1;
            assert(layer.keys[key].flags == features.flags);
        }
    }

    /* Collect both action categories and the engine stages required for each
     * type. */
    static const struct {
        uint8_t type, features;
        uint16_t actions;
    } kinds[] = {
        {ACTION_BUTTON, FEATURE_KEYS, BINDS_BUTTON},
        {ACTION_KEY, FEATURE_OUTPUT, BINDS_KEY},
        {ACTION_MOUSE, FEATURE_OUTPUT, BINDS_MOUSE},
        {ACTION_MEDIA, FEATURE_OUTPUT, BINDS_MEDIA},
        {ACTION_TURBO, FEATURE_TURBO, BINDS_TURBO},
        {ACTION_SHIFT, FEATURE_LAYERS, BINDS_LAYER},
        {ACTION_LAYER, FEATURE_LAYERS, BINDS_LAYER},
        {ACTION_MACRO, FEATURE_MACROS, BINDS_MACRO},
        {ACTION_MOVE, FEATURE_OUTPUT, BINDS_POINTER},
        {ACTION_SCROLL, FEATURE_OUTPUT, BINDS_POINTER},
        {ACTION_LEFT_STICK, FEATURE_OUTPUT, BINDS_STICK},
        {ACTION_RIGHT_STICK, FEATURE_OUTPUT, BINDS_STICK},
        {ACTION_LEFT_TRIGGER, FEATURE_OUTPUT, BINDS_TRIGGER},
        {ACTION_RIGHT_TRIGGER, FEATURE_OUTPUT, BINDS_TRIGGER},
        {ACTION_MOTION, FEATURE_OUTPUT, BINDS_MOTION},
    };
    for (unsigned type = 0; type <= UINT8_MAX; ++type) {
        uint32_t actions = 0x80000000;
        uint8_t features = FEATURE_GESTURES;
        layer.actions = actions;
        layer.features = features;
        for (unsigned i = 0; i < ARRAY_SIZE(kinds); ++i) {
            if (kinds[i].type == type) {
                actions |= kinds[i].actions;
                features |= kinds[i].features;
            }
        }
        const Action action = {.type = type};
        index_layer(&layer, &action);
        assert(layer.actions == actions && layer.features == features);
    }
    puts("Layer defaults, modifier passthrough, consumed buttons and feature masks passed");
}

/* An output that holds nothing. The media key at rest is 255. */
static void expect_cleared(const HeldOutputs *out)
{
    static const KeyboardResult no_keys;
    static const MouseResult no_mouse;
    const AnalogResult *analog = &out->analog;
    const FeedbackResult *feedback = &out->feedback;
    assert(!memcmp(&out->keyboard, &no_keys, sizeof no_keys));
    assert(!memcmp(&out->mouse, &no_mouse, sizeof no_mouse));
    assert(out->media.code == UINT8_MAX);
    assert(!analog->move_x && !analog->move_y && !analog->scroll);
    assert(!analog->left_stick[0] && !analog->left_stick[1]);
    assert(!analog->right_stick[0] && !analog->right_stick[1]);
    assert(!analog->left_trigger && !analog->right_trigger);
    assert(!analog->motion[0] && !analog->motion[1]);
    assert(!feedback->left && !feedback->right);
    assert(!feedback->local_left && !feedback->local_right);
    assert(!out->has_keyboard && !out->has_mouse && !out->has_media && !out->has_analog);
    assert(!out->has_feedback);
    assert(!out->force_left && !out->force_right && !out->force_lt && !out->force_rt);
}

static void check_switch(unsigned event, Edge leave)
{
    enum { SOURCE = 13 };
    static FrameResult out;
    ButtonState *key = &runtime.keys[SOURCE];
    selections = 0;

    /* Ignore unrelated and invalid entries. Layer 3 fails to load, so try
     * layer 2. */
    const uint8_t entries[][2] = {{1, 2},     {event, 4}, {event, 0},
                                  {event, 3}, {event, 2}, {event, 1}};
    clear_events(&runtime.events);
    for (unsigned i = 0; i < ARRAY_SIZE(entries); ++i)
        assert(add_event(&runtime.events, entries[i][0], entries[i][1], SOURCE));
    *key = (ButtonState){.gesture = FIRST_PRESS, .edge = EDGE_PRESS, .down = true, .latched = true};
    layer.mapped = 0;
    memset(&out, 0xff, sizeof out);
    assert(switch_layer(&runtime, &config, &layer, &out));
    assert(selections == 2 && selected[0] == 3 && selected[1] == 2);
    assert(layer.id == 2 && layer.mode == (event == EVENT_SHIFT ? 1 : 2));
    assert(layer.shift_key == SOURCE && layer.mapped == 1u << SOURCE);
    assert(!runtime.events.count);

    /* The gamepad part of the frame stays, the rest is let go. */
    for (unsigned i = 0; i < 4; ++i)
        assert(out.sticks[i] == -1);
    assert(out.buttons == 0xffff && out.lt == 0xffff && out.rt == 0xffff);
    expect_cleared(&out.extra);

    /* The caller must sample the physical keys again after changing layers. */
    assert(!key->since && !key->gesture && !key->edge && !key->down && !key->latched);
    const Edge stays[] = {EDGE_IDLE, EDGE_DOWN, leave == EDGE_RELEASE ? EDGE_PRESS : EDGE_RELEASE};
    for (unsigned i = 0; i < ARRAY_SIZE(stays); ++i) {
        key->edge = stays[i];
        assert(!switch_layer(&runtime, &config, &layer, &out) && selections == 2);
    }
    key->edge = leave;
    assert(switch_layer(&runtime, &config, &layer, &out));
    assert(selections == 3 && !selected[2]);
    assert(!layer.id && layer.shift_key == KEY_COUNT);
}

static void check_layer_switch(void)
{
    HeldOutputs outputs;
    memset(&outputs, 0xcc, sizeof outputs);
    clear_outputs(&outputs);
    expect_cleared(&outputs);

    memset(&runtime, 0, sizeof runtime);
    clear_layer(&layer);
    check_switch(EVENT_SHIFT, EDGE_RELEASE); /* held */
    check_switch(EVENT_LAYER, EDGE_PRESS);   /* toggled */
    puts("Held and toggled layers, failed selection, queue and button reset passed");
}

int main(void)
{
    check_load();
    check_defaults();
    check_modifiers();
    check_layer_switch();
    return 0;
}
