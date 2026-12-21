/* What the bindings do with a key: its edges and gestures, the actions they
 * press and release, the queue of delayed ones, macros and turbo, and what the
 * held actions add to a frame. */
#include "mapping/activation.h"
#include "mapping/button_states.h"
#include "mapping/event_queue.h"
#include "mapping/held_actions.h"
#include "mapping/macros.h"
#include "mapping/merge.h"
#include "mapping/turbo.h"
#include "base/util.h"
#include <assert.h>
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

static MappingRuntime rt;
static MappingConfig config;
static MappingLayer layer;

static void start_over(unsigned version)
{
    memset(&rt, 0, sizeof rt);
    memset(&config, 0, sizeof config);
    memset(&layer, 0, sizeof layer);
    config.version = version;
}

static void check_edges(void)
{
    static const struct {
        bool down;
        Edge edge;
        bool changed;
    } steps[] = {{0, EDGE_IDLE, 0},    {1, EDGE_PRESS, 1}, {1, EDGE_DOWN, 1},    {1, EDGE_DOWN, 0},
                 {0, EDGE_RELEASE, 1}, {1, EDGE_PRESS, 1}, {0, EDGE_RELEASE, 1}, {0, EDGE_IDLE, 1}};
    ButtonState key;
    memset(&key, 0x5a, sizeof key);
    reset_button(&key);
    assert(!key.since && !key.gesture && !key.edge && !key.down && !key.latched);
    for (unsigned now = 0; now < ARRAY_SIZE(steps); ++now) {
        key.down = steps[now].down;
        assert(update_edge(&key, now) == steps[now].changed);
        assert(button_edge(&key, steps[now].edge));
        if (steps[now].edge == EDGE_PRESS)
            assert(key.since == now);
    }
    puts("Press and release edges passed");
}

enum { GESTURE_KEY = PAD_M2 };

static void sample(uint32_t time, bool down, Gesture gesture, bool changed)
{
    const uint32_t bit = 1u << GESTURE_KEY;
    rt.buttons = down ? bit : 0;
    rt.keys[GESTURE_KEY].down = down;
    assert(update_buttons(&rt, &config, &layer, time) == changed);
    assert(rt.keys[GESTURE_KEY].gesture == gesture);
    assert(rt.pending == (gesture != GESTURE_IDLE ? bit : 0));
}

static void check_gestures(void)
{
    start_over(0);
    config.double_ms = 150;
    layer.mapped = 1u << GESTURE_KEY;
    layer.keys[GESTURE_KEY].gesture = 1;
    layer.keys[GESTURE_KEY].long_press = 1;
    layer.keys[GESTURE_KEY].double_press = 1;

    /* The tap timeout counts from the first press, including across timer
     * wrap. */
    const uint32_t start = 0xffffffc0;
    sample(start, 1, FIRST_PRESS, true);
    sample(start + 75, 0, WAIT_SECOND, true);
    sample(start + 76, 0, WAIT_SECOND, true);
    sample(start + 149, 0, WAIT_SECOND, false);
    sample(start + 150, 0, SINGLE_TAP, true);
    sample(start + 151, 0, GESTURE_IDLE, true);

    sample(200, 1, FIRST_PRESS, true);
    sample(201, 1, FIRST_DOWN, true);
    sample(220, 0, WAIT_SECOND, true);
    sample(280, 1, DOUBLE_PRESS, true);
    sample(281, 1, DOUBLE_DOWN, true);
    sample(290, 0, DOUBLE_RELEASE, true);
    sample(291, 0, GESTURE_IDLE, true);

    sample(320, 1, FIRST_PRESS, true);
    sample(321, 1, FIRST_DOWN, true);
    sample(619, 1, FIRST_DOWN, false);
    sample(620, 1, LONG_PRESS, true);
    sample(621, 1, LONG_DOWN, true);
    sample(750, 0, LONG_RELEASE, true);
    sample(751, 0, GESTURE_IDLE, true);
    puts("Pending gestures, double-press timeout, timer wrap and fixed hold threshold passed");
}

static void check_queue(void)
{
    static ActionQueue queue;
    events_init(&queue);
    for (unsigned i = 0; i < 32; ++i)
        assert(schedule_action(&queue, i, i + 1, 7, i % 3 ? 25 : UINT16_MAX));
    assert(!add_event(&queue, 1, 2, 3) && !schedule_action(&queue, 1, 2, 3, 4));
    assert(!append_event(&queue, &queue.items[0]) && queue.count == 32);

    /* What was carried out and what asks for a layer goes, the rest keeps its
     * order. */
    compact_events(&queue);
    clear_layer_events(&queue);
    assert(add_event(&queue, 42, 2, 3));
    unsigned count = 0;
    for (unsigned i = 0; i < 32; ++i) {
        if (i % 3 == 0 || i == EVENT_SHIFT || i == EVENT_LAYER)
            continue;
        const ActionEvent *event = &queue.items[count++];
        assert(event->type == i && event->code == i + 1 && event->source == 7);
        assert(event->delay == 25);
    }
    assert(queue.count == count + 1 && queue.items[count].type == 42);
    clear_events(&queue);
    assert(!queue.count);
}

static void check_holds(void)
{
    start_over(0);
    memset(rt.holds, 1, sizeof rt.holds);
    rt.held = UINT32_MAX;
    clear_buttons(&rt);
    assert(!rt.held);
    for (unsigned i = 0; i < 256; ++i)
        hold_button(&rt, PAD_RT);
    assert(rt.holds[PAD_RT] == 255);
    hold_button(&rt, PAD_A);
    for (unsigned i = 0; i < 254; ++i)
        release_button(&rt, PAD_RT);
    assert(rt.held == (1u << PAD_RT | 1u << PAD_A));
    release_button(&rt, PAD_RT);
    release_button(&rt, PAD_RT);
    assert(rt.held == 1u << PAD_A && !rt.holds[PAD_RT]);
    puts("Event queue bounds, order, layer changes and shared button holds passed");
}

static bool press(unsigned type, unsigned code, unsigned value)
{
    const Action action = {.type = type, .code = code, .value = value};
    return press_action(&rt, &action);
}

static bool release(unsigned type, unsigned code, unsigned value)
{
    const Action action = {.type = type, .code = code, .value = value};
    return release_action(&rt, &action);
}

static void expect_keyboard(const char *keys, unsigned modifiers)
{
    const KeyboardResult *keyboard = &rt.outputs.keyboard;
    uint8_t expected[sizeof keyboard->keys] = {0};
    memcpy(expected, keys, strlen(keys));
    assert(!memcmp(keyboard->keys, expected, sizeof expected));
    assert(keyboard->count == strlen(keys) && keyboard->modifiers == modifiers);
    assert(rt.outputs.has_keyboard == (*keys || modifiers));
}

static void check_held_keys(void)
{
    start_over(0);
    assert(!press(ACTION_BUTTON, KEY_COUNT, 0) && !press(ACTION_MACRO, 0, 0));
    assert(!release(ACTION_BUTTON, KEY_COUNT, 0) && !release(ACTION_MACRO, 0, 0));

    /* A key and a modifier stay down until all of their bindings let go. */
    for (unsigned i = 0; i < 4; ++i)
        assert(press(ACTION_KEY, "\4\5\6\6"[i], 3));
    expect_keyboard("\4\5\6", 3);
    assert(release(ACTION_KEY, 5, 3));
    expect_keyboard("\4\6", 3);
    assert(release(ACTION_KEY, 6, 3));
    expect_keyboard("\4\6", 3);
    for (unsigned i = 0; i < 3; ++i)
        assert(release(ACTION_KEY, "\4\6\6"[i], 3));
    expect_keyboard("", 0);

    /* These two codes are modifiers alone. */
    for (unsigned code = 0; code < 256; code += 255) {
        assert(press(ACTION_KEY, code, 0x80));
        expect_keyboard("", 0x80);
        assert(release(ACTION_KEY, code, 0x80));
        expect_keyboard("", 0);
    }
    for (unsigned code = 1; code < 12; ++code)
        assert(press(ACTION_KEY, code, 0));
    expect_keyboard("\1\2\3\4\5\6\7\10\11\12", 0);

    const HeldOutputs *held = &rt.outputs;
    assert(press(ACTION_MOUSE, 0, 0) && press(ACTION_MOUSE, 7, 0) && press(ACTION_MOUSE, 8, 0));
    assert(held->mouse.buttons[0] && held->mouse.buttons[7] && held->has_mouse);
    assert(release(ACTION_MOUSE, 0, 0) && held->has_mouse && !held->mouse.buttons[0]);
    assert(release(ACTION_MOUSE, 7, 0) && !held->has_mouse && !held->mouse.buttons[7]);

    /* A media key holds its code; a release leaves 255 behind. */
    assert(press(ACTION_MEDIA, 0x42, 0) && held->media.code == 0x42 && held->has_media);
    assert(release(ACTION_MEDIA, 0x42, 0) && held->media.code == UINT8_MAX && !held->has_media);
    puts("Shared keys, modifier counts, keyboard capacity, mouse and media actions passed");
}

/* What an analog action of `type` with `x` and `y` holds, and nothing else. */
static void expect_analog(unsigned type, int8_t x, int8_t y, bool down)
{
    const HeldOutputs *held = &rt.outputs;
    const AnalogResult *analog = &held->analog;
    uint16_t level = (uint8_t)x == 255 ? 1023 : 4 * (uint8_t)x;
#define HOLDS(field, kind, value) assert(analog->field == (down && type == (kind) ? (value) : 0))
    HOLDS(move_x, ACTION_MOVE, x);
    HOLDS(move_y, ACTION_MOVE, y);
    HOLDS(scroll, ACTION_SCROLL, x);
    HOLDS(left_stick[0], ACTION_LEFT_STICK, x);
    HOLDS(left_stick[1], ACTION_LEFT_STICK, y);
    HOLDS(right_stick[0], ACTION_RIGHT_STICK, x);
    HOLDS(right_stick[1], ACTION_RIGHT_STICK, y);
    HOLDS(left_trigger, ACTION_LEFT_TRIGGER, level);
    HOLDS(right_trigger, ACTION_RIGHT_TRIGGER, level);
    HOLDS(motion[0], ACTION_MOTION, (uint8_t)x);
    HOLDS(motion[1], ACTION_MOTION, (uint8_t)y);
#undef HOLDS
    assert(held->has_analog == down && !held->has_feedback);
    assert(held->force_left == (down && type == ACTION_LEFT_STICK));
    assert(held->force_right == (down && type == ACTION_RIGHT_STICK));
    assert(held->force_lt == (down && type == ACTION_LEFT_TRIGGER));
    assert(held->force_rt == (down && type == ACTION_RIGHT_TRIGGER));
}

static void check_analog_actions(void)
{
    /* Each analog action holds its values while pressed, and a stick or a
     * trigger takes over its axis. A release clears them, and that of a move
     * also drops the remainder of the mouse. */
    start_over(0);
    for (unsigned type = ACTION_MOVE; type <= ACTION_MOTION; ++type) {
        for (unsigned value = 0; value < 256; ++value) {
            assert(press(type, value, 76));
            expect_analog(type, (int8_t)value, 76, true);
            rt.mouse_x = 5;
            rt.mouse_y = -6;
            assert(release(type, value, 76));
            expect_analog(type, 0, 0, false);
            bool moved = type == ACTION_MOVE;
            assert(rt.mouse_x == (moved ? 0 : 5) && rt.mouse_y == (moved ? 0 : -6));
        }
    }
    puts("Analog actions passed");
}

static void activate(Action action, bool pulse)
{
    rt.events.count = 0;
    memset(rt.events.items, 0, sizeof rt.events.items);
    activate_action(&rt, &config, &action, 7, pulse, 1);
}

static void expect_event(unsigned index, ActionEvent expected)
{
    assert(index < rt.events.count);
    const ActionEvent *event = &rt.events.items[index];
    assert(event->type == expected.type && event->code == expected.code);
    assert(event->source == 7 && event->delay == expected.delay);
    assert(event->action == expected.action && event->value == expected.value);
}

static void check_activation(void)
{
    static const struct {
        Action action;
        ActionEvent event;
    } single[] = {
        /* A pulse ends 20 ms later. */
        {{.type = ACTION_BUTTON, .code = 4}, {EVENT_RELEASE, 4, 7, 20, 0, 0}},
        {{.type = ACTION_KEY, .code = 5, .value = 3}, {EVENT_END_ACTION, 5, 7, 20, ACTION_KEY, 3}},
        {{.type = ACTION_MOUSE, .code = 2}, {EVENT_END_ACTION, 2, 7, 20, ACTION_MOUSE, 0}},
        {{.type = ACTION_MEDIA, .code = 104}, {EVENT_END_ACTION, 104, 7, 20, ACTION_MEDIA, 0}},
        {{.type = ACTION_MOVE, .code = 32, .value = 16},
         {EVENT_END_ACTION, 0, 7, 20, ACTION_MOVE, 0}},
        {{.type = ACTION_SHIFT, .code = 3}, {EVENT_SHIFT, 3, 7, 0, 0, 0}},
        {{.type = ACTION_LAYER, .code = 2}, {EVENT_LAYER, 2, 7, 0, 0, 0}},
    };
    start_over(0);
    for (unsigned i = 0; i < ARRAY_SIZE(single); ++i) {
        activate(single[i].action, true);
        assert(rt.events.count == 1);
        expect_event(0, single[i].event);
    }
    activate((Action){.type = ACTION_KEY, .code = 6}, false);
    assert(!rt.events.count);

    static const Action macro = {.type = ACTION_MACRO, .code = 2};
    activate(macro, false);
    assert(rt.events.count == 1);
    expect_event(0, (ActionEvent){EVENT_START_MACRO, 2, 7, 0, 0, 0});
    activate(macro, true);
    assert(rt.events.count == 2);
    expect_event(0, (ActionEvent){EVENT_START_MACRO, 2, 7, 0, 0, 0});
    expect_event(1, (ActionEvent){EVENT_STOP_MACRO, 2, 7, 20, 0, 0});
    puts("Pulse durations, key modifiers, layer events and macro start and stop passed");
}

/* Macro 7 of the layer, played by the first player. Mode 0 plays once, 1
 * repeats, 2 repeats and finishes the round it is stopped in, 3 holds. */
enum { ONCE, REPEAT, FINISH_REPEAT, HOLD };

static void begin_macro(unsigned mode, const MacroStep *steps, unsigned count, unsigned source)
{
    layer.macros[0] = (Macro){.id = 7, .mode = mode, .interval = 20, .count = count};
    memcpy(layer.macros[0].steps, steps, count * sizeof *steps);
    layer.macro_index[0] = &layer.macros[0];
    layer.macro_count = 1;
    start_macro(&rt, &config, &layer, 7, source);
    assert(rt.players[0].id == 7 && rt.players[0].active == PLAYER_START);
}

static void play(unsigned elapsed, PlayerState state, uint32_t held, unsigned keys)
{
    run_macros(&rt, &layer, elapsed);
    assert(rt.players[0].active == state && rt.players[0].held == held);
    assert(rt.outputs.keyboard.count == keys);
}

static void check_macros(void)
{
    static const MacroStep tap[] = {{0, {.type = ACTION_BUTTON, .code = 5}, 0}};
    static const MacroStep steps[] = {{0, {.type = ACTION_BUTTON, .code = 2}, 0},
                                      {0, {.type = ACTION_KEY, .code = 4}, 5},
                                      {1, {.type = ACTION_BUTTON, .code = 2}, 8},
                                      {1, {.type = ACTION_KEY, .code = 4}, 10}};
    static const MacroStep key[] = {{0, {.type = ACTION_KEY, .code = 9}, 0}};
    start_over(10);

    /* A zero-duration button press remains visible for exactly one frame. */
    begin_macro(ONCE, tap, 1, 17);
    play(8, PLAYER_RUNNING, 32, 0);
    play(1, PLAYER_IDLE, 0, 0);

    /* The first frame starts at zero. A second owner must not restart the
     * sequence. */
    begin_macro(REPEAT, steps, 4, 17);
    play(8, PLAYER_RUNNING, 4, 0);
    play(5, PLAYER_RUNNING, 4, 1);
    start_macro(&rt, &config, &layer, 7, 42);
    assert(rt.players[0].owners == (UINT64_C(1) << 42 | UINT64_C(1) << 17));
    remove_macro_owner(&rt, &config, &layer, 7, 17);
    play(3, PLAYER_RUNNING, 0, 1);
    play(2, PLAYER_DELAY, 0, 0);
    play(19, PLAYER_DELAY, 0, 0);
    play(1, PLAYER_RUNNING, 4, 0);
    remove_macro_owner(&rt, &config, &layer, 7, 42);
    play(1, PLAYER_IDLE, 0, 0);

    begin_macro(FINISH_REPEAT, steps, 4, 17);
    play(1, PLAYER_RUNNING, 4, 0);
    stop_macro(&rt, &layer, 7);
    play(5, PLAYER_RUNNING, 4, 1);
    play(5, PLAYER_IDLE, 0, 0);

    begin_macro(HOLD, key, 1, 17);
    play(1, PLAYER_RUNNING, 0, 1);
    play(100, PLAYER_RUNNING, 0, 1);
    stop_macro(&rt, &layer, 7);
    play(1, PLAYER_IDLE, 0, 0);
    puts("Macro ownership, timed steps, repeat delay, hold and cancellation passed");
}

static void check_events(void)
{
    static const struct {
        uint8_t elapsed, down, pending;
    } steps[] = {{9, 0, 4}, {1, 1, 3}, {0, 1, 3}, {25, 0, 2}};
    start_over(0);
    assert(schedule_action(&rt.events, EVENT_PRESS, 5, 1, 10));
    assert(schedule_action(&rt.events, EVENT_RELEASE, 5, 1, 30));
    assert(schedule_action(&rt.events, EVENT_SHIFT, 5, 1, 0));
    assert(schedule_action(&rt.events, EVENT_LAYER, 5, 1, 0));
    for (unsigned i = 0; i < ARRAY_SIZE(steps); ++i) {
        run_events(&rt, &config, &layer, NULL, steps[i].elapsed);
        assert(rt.held == (uint32_t)steps[i].down << 5 && rt.events.count == steps[i].pending);
    }
    /* What asks for a layer waits for switch_layer(). */
    assert(rt.events.items[0].type == EVENT_SHIFT && rt.events.items[1].type == EVENT_LAYER);
}

static void check_turbo(void)
{
    static const uint8_t sources[] = {0, 63, 31, 0};
    const uint64_t first = UINT64_C(1) << 63, second = UINT64_C(1) << 31;
    enum { X = 3, Y = 5, OTHER = 7, BOTH = 1 << X | 1 << Y };
    start_over(10);
    for (unsigned i = 0; i < ARRAY_SIZE(sources); ++i)
        add_turbo_owner(&rt, &config, X, 0, sources[i]);
    assert(rt.turbo[0].owners == (first | second | 1));
    add_turbo_owner(&rt, &config, Y, 2, 4);
    add_turbo_owner(&rt, &config, OTHER, 2, 2); /* both timers are taken */

    static const struct {
        uint8_t elapsed, held;
    } steps[] = {{0, BOTH}, {9, BOTH}, {1, 1 << Y}, {10, 1 << X}, {10, 0}, {10, BOTH}};
    for (unsigned i = 0; i < ARRAY_SIZE(steps); ++i) {
        run_turbo(&rt, steps[i].elapsed);
        assert(rt.held == steps[i].held);
    }

    const struct {
        uint8_t source;
        uint64_t remaining;
    } releases[] = {{31, first | 1}, {63, 1}, {63, 1}, {0, 0}};
    for (unsigned i = 0; i < ARRAY_SIZE(releases); ++i) {
        remove_turbo_owner(&rt, &config, X, releases[i].source);
        assert(rt.turbo[0].owners == releases[i].remaining);
        assert(rt.held == (releases[i].remaining ? BOTH : 1 << Y));
    }
    remove_turbo_owner(&rt, &config, Y, OWNER_LIMIT);
    assert(!rt.held);

    /* Before version 10 nobody counts the owners: any release stops it. */
    config.version = 9;
    add_turbo_owner(&rt, &config, X, 1, 2);
    assert(rt.held == 1 << X);
    remove_turbo_owner(&rt, &config, X, 5);
    assert(!rt.held);
    add_turbo_owner(&rt, &config, Y, 1, 2);
    clear_turbo(&rt);
    assert(!rt.held && !rt.turbo[0].phase);
    puts("Timed releases, layer events, shared turbo owners and both auto-fire timers passed");
}

static void check_merge(void)
{
    static FrameResult out;
    start_over(0);

    /* Plain buttons skip the extra reports. Mask consumed and non-gamepad
     * bits. */
    rt.buttons = 1 << PAD_M1 | 3;
    layer.consumed = 1;
    merge_actions(&rt, &layer, &out);
    assert(out.buttons == 2);

    /* A binding and an active macro can hold additional buttons. */
    rt.held = 4;
    layer.features = FEATURE_MACROS;
    rt.players[0].active = PLAYER_START;
    rt.players[0].held = 8;
    rt.players[1].held = 16;
    merge_actions(&rt, &layer, &out);
    assert(out.buttons == 0xe);

    /* The curve stage has already contributed mouse movement and rumble. */
    layer.actions = BINDS_KEY | BINDS_MOUSE | BINDS_MEDIA | BINDS_POINTER | BINDS_STICK |
                    BINDS_TRIGGER | BINDS_MOTION;
    out.extra.mouse = (MouseResult){.buttons = {true}, .dx = 120, .dy = -120, .wheel = 7};
    out.extra.feedback = (FeedbackResult){15, 90, 3, 4};
    out.extra.has_mouse = out.extra.has_feedback = true;
    HeldOutputs *held = &rt.outputs;
    held->mouse = (MouseResult){.buttons = {false, true}, .dx = 20, .dy = -20, .wheel = -9};
    held->media.code = 42;
    held->analog = (AnalogResult){.move_x = 19,
                                  .move_y = -19,
                                  .left_stick = {-2, 3},
                                  .right_trigger = 999,
                                  .motion = {60, 30}};
    held->has_mouse = held->has_media = held->has_analog = true;
    held->force_left = held->force_rt = true;
    merge_actions(&rt, &layer, &out);
    const HeldOutputs *extra = &out.extra;
    assert(extra->mouse.buttons[0] && extra->mouse.buttons[1] && !extra->mouse.buttons[2]);
    assert(extra->mouse.dx == 127 && extra->mouse.dy == -128 && extra->mouse.wheel == -2);
    assert(extra->has_media && extra->media.code == 42);
    assert(extra->feedback.left == 60 && extra->feedback.right == 90);
    assert(extra->feedback.local_left == 3 && extra->feedback.local_right == 4);
    assert(out.sticks[0] == -512 && out.sticks[1] == 768 && !out.sticks[2] && !out.sticks[3]);
    assert(!out.lt && out.rt == 999);
    assert(!extra->analog.move_x && !extra->analog.move_y);
    merge_actions(&rt, &layer, &out);
    assert(extra->analog.move_x == 1 && extra->analog.move_y == -1);
    puts("Consumed buttons, macro holds, mouse accumulation and analog overrides passed");
}

int main(void)
{
    check_edges();
    check_gestures();
    check_queue();
    check_holds();
    check_held_keys();
    check_analog_actions();
    check_activation();
    check_macros();
    check_events();
    check_turbo();
    check_merge();
    return 0;
}
