/* The zones of triggers and sticks: which ones a value is in, what entering
 * and leaving them presses and releases, and who owns a turbo they share. */
#include "mapping/zones.h"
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

static void scan(FrameResult out)
{
    const FrameResult before = out;
    update_zones(&rt, &config, &layer, NULL, &out, 4);
    assert(!memcmp(out.sticks, before.sticks, sizeof out.sticks));
    assert(out.lt == before.lt && out.rt == before.rt);
}

static void check_trigger_zones(void)
{
    /* Move from zone 0 to 1 and back. A held zone must not press the key
     * twice. */
    static const struct {
        uint16_t value;
        uint8_t active;
        uint16_t held;
    } steps[] = {{23, 0, 0},        {44, 1, 1 << 7},  {340, 1, 1 << 7}, {1023, 2, 1 << 9},
                 {1023, 2, 1 << 9}, {300, 1, 1 << 7}, {0, 0, 0}};
    start_over(0);
    layer.triggers[LEFT] = (TriggerZones){true,
                                          2,
                                          {{6, 80, {.type = ACTION_BUTTON, .code = 7}},
                                           {85, 255, {.type = ACTION_BUTTON, .code = 9}}}};
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        scan((FrameResult){.lt = steps[i].value});
        assert(rt.zones.trigger_active[LEFT] == steps[i].active && rt.held == steps[i].held);
        assert(rt.holds[7] <= 1 && rt.holds[9] <= 1);
    }

    /* Two trigger zones can share one turbo channel starting with version 10.
     * Older mappings have no turbo in a zone. */
    for (unsigned version = 9; version <= 10; ++version) {
        static const struct {
            uint16_t left, right;
            uint64_t owners;
        } turns[] = {
            {900, 0, UINT64_C(1) << OWNER_LEFT_TRIGGER},
            {900, 800, UINT64_C(1) << OWNER_LEFT_TRIGGER | UINT64_C(1) << OWNER_RIGHT_TRIGGER},
            {0, 900, UINT64_C(1) << OWNER_RIGHT_TRIGGER},
            {0, 0, 0}};
        start_over(version);
        layer.triggers[LEFT] = layer.triggers[RIGHT] =
            (TriggerZones){true, 1, {{6, 255, {.type = ACTION_TURBO, .code = 7, .value = 25}}}};
        for (unsigned i = 0; i < sizeof turns / sizeof turns[0]; ++i) {
            scan((FrameResult){.lt = turns[i].left, .rt = turns[i].right});
            uint64_t owners = version == 10 ? turns[i].owners : 0;
            assert(rt.turbo[0].owners == owners && rt.held == (owners ? 1 << 7 : 0));
        }
    }
    puts("Trigger transitions, hysteresis, shared turbo owners and releases passed");
}

static void scan_sticks(int x, int y, int right_y)
{
    scan((FrameResult){.sticks = {x, y, 0, right_y}});
}

static Action moves(int8_t x, int8_t y)
{
    Action action = {.type = ACTION_MOVE};
    action.x = x;
    action.y = y;
    return action;
}

static void check_stick_movement(void)
{
    /* At 45 degrees, movement in the up and right sectors adds and
     * saturates. */
    static const struct {
        int16_t x, y;
        uint16_t active;
        int8_t dx, dy;
    } steps[] = {{20000, 0, 2, 70, -80},
                 {20000, 20000, 3, 127, -128},
                 {0, 20000, 1, 90, -90},
                 {0, 0, 0, 0, 0}};
    enum { SECTOR_UP = 0, SECTOR_RIGHT = 3 };
    start_over(0);
    layer.sticks[LEFT] = (StickZones){
        true, 0, 2, {{1, 255, SECTOR_UP, moves(90, -90)}, {1, 255, SECTOR_RIGHT, moves(70, -80)}}};
    HeldOutputs *held = &rt.outputs;
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        scan_sticks(steps[i].x, steps[i].y, 0);
        assert(rt.zones.stick_active[LEFT] == steps[i].active);
        assert(held->analog.move_x == steps[i].dx && held->analog.move_y == steps[i].dy);
        assert(held->has_analog == !!steps[i].active);
    }

    /* Releasing movement clears fractional pixels but preserves other analog
     * actions. */
    for (unsigned other = 0; other < 7; ++other) {
        bool *const forces[] = {&held->force_left, &held->force_right, &held->force_lt,
                                &held->force_rt};
        scan_sticks(20000, 0, 0);
        rt.mouse_x = 10;
        rt.mouse_y = -20;
        held->analog.scroll = other == 0;
        held->analog.motion[0] = other == 1;
        held->analog.motion[1] = other == 2;
        for (unsigned i = 0; i < 4; ++i)
            *forces[i] = other == 3 + i;
        scan_sticks(0, 0, 0);
        assert(!rt.mouse_x && !rt.mouse_y);
        assert(!held->analog.move_x && !held->analog.move_y && held->has_analog);
        held->analog.scroll = held->analog.motion[0] = held->analog.motion[1] = 0;
        for (unsigned i = 0; i < 4; ++i)
            *forces[i] = false;
    }
}

static void check_stick_owners(void)
{
    /* Left and right sticks use separate slots even when sharing one turbo
     * action. */
    static const struct {
        int16_t left, right;
        uint64_t owners;
    } steps[] = {{20000, 0, UINT64_C(1) << OWNER_LEFT_STICK},
                 {20000, 20000, UINT64_C(1) << OWNER_LEFT_STICK | UINT64_C(1) << OWNER_RIGHT_STICK},
                 {0, 20000, UINT64_C(1) << OWNER_RIGHT_STICK},
                 {0, 0, 0}};
    start_over(10);
    layer.sticks[LEFT] = layer.sticks[RIGHT] =
        (StickZones){true, 0, 1, {{1, 255, 0, {.type = ACTION_TURBO, .code = 7, .value = 25}}}};
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        scan_sticks(0, steps[i].left, steps[i].right);
        assert(rt.turbo[0].owners == steps[i].owners);
    }
    puts("Stick zone overlap, movement saturation, release and turbo ownership passed");
}

int main(void)
{
    /* The owners are bits of one mask, 24 keys, then the zones. */
    assert(OWNER_LEFT_TRIGGER == 24 && OWNER_RIGHT_TRIGGER == 28);
    assert(OWNER_LEFT_STICK == 32 && OWNER_RIGHT_STICK == 40);
    check_trigger_zones();
    check_stick_movement();
    check_stick_owners();
    return 0;
}
