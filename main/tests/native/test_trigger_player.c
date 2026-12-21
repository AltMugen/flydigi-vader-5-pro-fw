/* The trigger player of haptics/player.c, through its public functions: what
 * the mapping sees of a trigger that plays a program, what a new program, a
 * reset and the effect tables do to it, and the samples of a step. */
#include "haptics/player.h"
#include "haptics/units.h"
#include "haptics/waveforms.h"
#include <assert.h>
#include <stdio.h>

static TriggerProgram one_shot(uint8_t press, uint8_t release)
{
    return (TriggerProgram){.press = press,
                            .release = release,
                            .gain = GAIN_UNITY,
                            .start_gain = GAIN_UNITY,
                            .end_gain = GAIN_UNITY,
                            .waveform = 1,
                            .release_waveform = UINT8_MAX};
}

static void load(Side side, uint8_t press, uint8_t release)
{
    TriggerProgram program = one_shot(press, release);
    player_load(side, &program);
}

/* A program without a press or a release point leaves the trigger alone. */
static void check_no_points(void)
{
    player_init();
    for (Side side = LEFT; side < SIDES; ++side)
        for (unsigned value = 0; value < 256; ++value)
            assert(player_latch(side, value) == value);

    /* Nor does a side that does not exist. */
    load(LEFT, 100, 80);
    load(RIGHT, 100, 80);
    for (unsigned value = 0; value < 256; ++value)
        assert(player_latch(SIDES, value) == value);
    puts("Triggers without a program passed");
}

/* A release point below the press point is where the trigger lets go. */
static void check_latch(void)
{
    player_init();
    load(LEFT, 100, 80);
    assert(player_latch(LEFT, 0) == 0 && player_latch(LEFT, 99) == 0);
    assert(player_latch(LEFT, 100) == 255);
    assert(player_latch(LEFT, 255) == 255 && player_latch(LEFT, 80) == 255);
    assert(player_latch(LEFT, 79) == 0);
    assert(player_latch(LEFT, 99) == 0 && player_latch(LEFT, 80) == 0);
    assert(player_latch(LEFT, 100) == 255);

    /* The other side has no program and is not touched. */
    assert(player_latch(RIGHT, 100) == 100 && player_latch(RIGHT, 0) == 0);
    puts("The latch between press and release passed");
}

/* Without a release point below the press point, the trigger lets go
 * RELEASE_HYSTERESIS below the press point. */
static void check_hysteresis(void)
{
    const uint8_t releases[] = {0, 100, 101, 255};
    for (unsigned i = 0; i < sizeof releases; ++i) {
        player_init();
        load(RIGHT, 100, releases[i]);
        assert(player_latch(RIGHT, 99) == 0 && player_latch(RIGHT, 100) == 255);
        assert(player_latch(RIGHT, 100 - RELEASE_HYSTERESIS) == 255);
        assert(player_latch(RIGHT, 100 - RELEASE_HYSTERESIS - 1) == 0);
    }

    /* A press point at or below the hysteresis leaves nothing to let go at:
     * once held, the trigger stays held until a reset or a new program. This
     * includes the sustained programs of player_select() with a press point
     * of zero, which hold the trigger at once. */
    for (unsigned press = 0; press <= RELEASE_HYSTERESIS; ++press) {
        player_init();
        load(LEFT, press, press ? 0 : UINT8_MAX);
        if (press)
            assert(player_latch(LEFT, press - 1) == 0);
        assert(player_latch(LEFT, press) == 255);
        assert(player_latch(LEFT, 0) == 255);
        player_reset(LEFT);
        assert(player_latch(LEFT, 0) == (press ? 0 : 255));
        assert(player_latch(LEFT, press) == 255);
        load(LEFT, press, press ? 0 : UINT8_MAX);
        assert(player_latch(LEFT, 0) == (press ? 0 : 255));
    }
    puts("Release hysteresis passed");
}

/* A reset and player_init() let go of the trigger; the program stays after a
 * reset. */
static void check_reset(void)
{
    player_init();
    load(LEFT, 100, 80);
    load(RIGHT, 100, 80);
    assert(player_latch(LEFT, 200) == 255 && player_latch(RIGHT, 200) == 255);
    player_reset(LEFT);
    assert(player_latch(LEFT, 90) == 0 && player_latch(RIGHT, 90) == 255);
    assert(player_latch(LEFT, 100) == 255);
    player_reset(SIDES); /* changes nothing */
    assert(player_latch(LEFT, 90) == 255);

    player_init();
    assert(player_latch(LEFT, 90) == 90 && player_latch(RIGHT, 90) == 90);
    puts("Reset of the latch passed");
}

/* A new program for a trigger that is held starts with the trigger let go. */
static void check_load_while_held(void)
{
    player_init();
    load(LEFT, 100, 80);
    assert(player_latch(LEFT, 120) == 255);
    load(LEFT, 200, 150);
    /* 160 is below the new press point. */
    assert(player_latch(LEFT, 160) == 0);
    assert(player_latch(LEFT, 200) == 255);
    assert(player_latch(LEFT, 160) == 255);
    assert(player_latch(LEFT, 149) == 0);

    /* A program without points in between lets go too, and the next program
     * starts from there. */
    assert(player_latch(LEFT, 200) == 255);
    load(LEFT, 0, 0);
    assert(player_latch(LEFT, 10) == 10);
    load(LEFT, 200, 150);
    assert(player_latch(LEFT, 160) == 0);

    /* A program for a side that does not exist, or none, changes nothing. */
    assert(player_latch(LEFT, 200) == 255);
    load(SIDES, 10, 5);
    player_load(LEFT, NULL);
    assert(player_latch(LEFT, 160) == 255);
    puts("A new program for a held trigger passed");
}

static void check_select(void)
{
    player_init();
    assert(player_select(SIDES + 1, 0, 1, 1, 50) == PLAYER_BAD_SIDE);
    assert(player_select(255, 0, 1, 1, 50) == PLAYER_BAD_SIDE);
    assert(player_select(LEFT, 2, 1, 1, 50) == PLAYER_BAD_TYPE);
    assert(player_select(LEFT, 0, 0, 1, 50) == PLAYER_NO_RANGE);
    assert(player_select(LEFT, 0, 1, 0, 50) == PLAYER_NO_RANGE);
    assert(player_select(LEFT, 1, 0, 1, 50) == PLAYER_NO_RANGE);
    /* None of them loaded anything. */
    assert(player_latch(LEFT, 60) == 60 && player_latch(RIGHT, 60) == 60);

    /* A short program lets go RELEASE_HYSTERESIS below its press point. */
    assert(player_select(RIGHT, 1, 1, 0, 50) == PLAYER_OK);
    assert(player_latch(LEFT, 60) == 60);
    assert(player_latch(RIGHT, 49) == 0 && player_latch(RIGHT, 50) == 255);
    assert(player_latch(RIGHT, 40) == 255 && player_latch(RIGHT, 39) == 0);

    /* A sustained one has no release point below its press point either. */
    assert(player_select(SIDES, 0, 1, 1, 50) == PLAYER_OK);
    for (Side side = LEFT; side < SIDES; ++side) {
        player_reset(side);
        assert(player_latch(side, 49) == 0 && player_latch(side, 50) == 255);
        assert(player_latch(side, 40) == 255 && player_latch(side, 39) == 0);
    }
    puts("Trigger effects passed");
}

static void render(uint8_t left, uint8_t right, bool started, const uint8_t expected[SIDES][2])
{
    uint8_t travel[SIDES] = {left, right}, out[SIDES][STEP_SAMPLES];
    assert(player_render(travel, out) == started);
    for (Side side = LEFT; side < SIDES; ++side)
        for (unsigned i = 0; i < STEP_SAMPLES; ++i)
            assert(out[side][i] == expected[side][i]);
}

static void check_one_shot(void)
{
    player_init();
    const uint8_t *samples = waveforms[1].samples;
    const uint8_t silent[SIDES][2] = {{128, 128}, {128, 128}};
    render(0, 0, false, silent);
    load(LEFT, 50, 40);

    /* The first step after a load only takes the travel. */
    render(60, 0, false, silent);
    render(0, 0, false, silent);

    /* Down past the press point the waveform starts, at unity gain. */
    render(60, 0, true, (const uint8_t[SIDES][2]){{samples[0], samples[1]}, {128, 128}});
    render(60, 0, false, (const uint8_t[SIDES][2]){{samples[2], samples[3]}, {128, 128}});

    /* Up past the release point: the program has no waveform for it, so the
     * one playing goes on, yet the step reports one as started. */
    render(30, 0, true, (const uint8_t[SIDES][2]){{samples[4], samples[5]}, {128, 128}});

    /* At rest the player stops. */
    render(5, 0, false, silent);
    render(30, 0, false, silent);
    puts("One-shot programs passed");
}

int main(void)
{
    check_no_points();
    check_latch();
    check_hysteresis();
    check_reset();
    check_load_while_held();
    check_select();
    check_one_shot();
    return 0;
}
