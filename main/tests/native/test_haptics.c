/* What reaches the grip motors for host rumble and for the controller's own
 * pulses, with the real haptics code built for and run on the build machine.
 * The motor outputs are recorded once per millisecond. */
#include "base/clock.h"
#include "base/motors.h"
#include "haptics/channels.h"
#include "haptics/source_policy.h"
#include "haptics/grips.h"
#include "haptics/haptics.h"
#include "haptics/notify.h"
#include "haptics/profile.h"
#include "haptics/required.h"
#include "haptics/triggers.h"
#include "haptics/units.h"
#include "profile/defaults.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HISTORY = 4000 };

static uint32_t now;
static HapticProfile profile;
static uint8_t left, right;
static uint16_t trigger_duty_now[SIDES];
static uint8_t left_at[HISTORY], right_at[HISTORY];
static unsigned recorded;
static Controls controls;
static Feedback feedback;

uint32_t ticks(void)
{
    return now;
}

void delay_ms(uint32_t ms)
{
    now += ms;
}

void drive_grips(uint8_t l, uint8_t r)
{
    left = l;
    right = r;
}

void drive_trigger(Side side, uint16_t duty)
{
    trigger_duty_now[side] = duty;
}

void trigger_sample(uint8_t l, uint8_t r)
{
    (void)l, (void)r;
}

void stop_motors(void)
{
    left = right = 0;
}

void stop_triggers(void) {}

void motor_stats(MotorStats *stats)
{
    memset(stats, 0, sizeof *stats);
}

const HapticProfile *haptic_profile(void)
{
    return &profile;
}

void save_haptic_profile(const HapticProfile *edited)
{
    profile = *edited;
}

/* Runs the engine for some milliseconds and starts a fresh recording. */
static void run(unsigned ms, bool active)
{
    assert(ms <= HISTORY);
    recorded = ms;
    for (unsigned i = 0; i < ms; ++i) {
        ++now;
        haptics_update(&controls, &feedback, 1, active);
        left_at[i] = left;
        right_at[i] = right;
    }
}

static void rumble(uint8_t weak, uint8_t strong)
{
    controls.mapped.left = weak;
    controls.mapped.right = strong;
}

static void fail(const char *what, unsigned at)
{
    printf("%s at %u ms: motors are %u, %u\n", what, at, left_at[at], right_at[at]);
    exit(1);
}

/* The recording holds one level pair from first to before last, give or take
 * two milliseconds at each end: a phase that starts inside a step is one
 * millisecond short, and that adds up over a pulse train. */
static void expect_span(unsigned first, unsigned last, uint8_t l, uint8_t r, const char *what)
{
    for (unsigned i = first + 2; i + 2 < last && i < recorded; ++i) {
        if (left_at[i] != l || right_at[i] != r)
            fail(what, i);
    }
}

static void check_rumble(void)
{
    /* With no request the motors are off. */
    feedback.active = 1;
    rumble(0, 0);
    run(20, true);
    expect_span(0, 20, 0, 0, "idle");

    /* A stronger request never drives a motor more weakly, any request at all
     * turns the motor, and the request's end stops it. */
    uint8_t previous_left = 0, previous_right = 0;
    for (unsigned level = 1; level <= 255; ++level) {
        rumble(level, level);
        run(3, true);
        assert(left && right);
        assert(left >= previous_left && right >= previous_right);
        previous_left = left;
        previous_right = right;
    }
    rumble(0, 0);
    run(3, true);
    assert(!left && !right);

    /* The two motors are driven independently. */
    rumble(200, 0);
    run(3, true);
    assert(left && !right);
    rumble(0, 200);
    run(3, true);
    assert(!left && right);

    /* A host that has not enabled feedback gets none. */
    feedback.active = 0;
    rumble(200, 200);
    run(20, true);
    expect_span(0, 20, 0, 0, "feedback disabled");
    feedback.active = 1;
    rumble(0, 0);
    run(3, true);
}

static void check_pulses(void)
{
    /* Two pulses of 200 ms at the requested levels, 250 ms apart, then rest. */
    request_pulse((Pulse){PULSE_CUSTOM, 128, 90, 200, 250, 2});
    run(1200, true);
    expect_span(0, 200, 128, 90, "first pulse");
    expect_span(200, 450, 0, 0, "gap");
    expect_span(450, 650, 128, 90, "second pulse");
    expect_span(650, 1200, 0, 0, "after the pulses");

    /* A pulse takes the motors from a running rumble and gives them back. */
    rumble(200, 200);
    run(20, true);
    uint8_t rumble_left = left, rumble_right = right;
    assert(rumble_left && rumble_right);
    request_pulse((Pulse){PULSE_CUSTOM, 64, 64, 50, 0, 1});
    run(100, true);
    expect_span(0, 50, 64, 64, "pulse over rumble");
    expect_span(52, 100, rumble_left, rumble_right, "rumble after the pulse");
    rumble(0, 0);
    run(3, true);

    /* A cancel request ends a pulse at once. */
    request_pulse((Pulse){PULSE_CUSTOM, 64, 64, 300, 0, 1});
    run(100, true);
    expect_span(0, 100, 64, 64, "pulse before cancel");
    request_pulse((Pulse){.type = PULSE_CANCEL});
    run(300, true);
    expect_span(0, 300, 0, 0, "after cancel");

    /* The long cue is a strong kick, then a weaker hold; an ordinary pulse
     * requested during it does not replace it. */
    request_pulse((Pulse){.type = PULSE_LONG});
    run(100, true);
    assert(left_at[10] > left_at[90] && left_at[90] > 0);
    assert(right_at[10] > right_at[90] && right_at[90] > 0);
    uint8_t hold_left = left, hold_right = right;
    request_pulse((Pulse){PULSE_CUSTOM, 255, 255, 1000, 0, 1});
    run(200, true);
    expect_span(0, 200, hold_left, hold_right, "long cue under a pulse request");
    run(1000, true);
    expect_span(200, 1000, 0, 0, "after the long cue");
}

static void check_inactive(void)
{
    /* Without a host a running pulse stops, and one requested meanwhile is
     * dropped instead of playing when the host returns. */
    request_pulse((Pulse){PULSE_CUSTOM, 64, 64, 300, 0, 1});
    run(50, true);
    expect_span(0, 50, 64, 64, "pulse with a host");
    run(50, false);
    expect_span(0, 50, 0, 0, "pulse without a host");
    request_pulse((Pulse){PULSE_CUSTOM, 64, 64, 300, 0, 1});
    run(50, false);
    expect_span(0, 50, 0, 0, "pulse requested without a host");
    run(400, true);
    expect_span(0, 400, 0, 0, "host returns");
}

/* A point of what a grip motor is given for the level a host asks for. */
typedef struct {
    uint8_t asked, given;
} GripPoint;

/* The points of the factory tables: the left grip, the weak motor, and the
 * right one, the strong motor. Between two points the level is interpolated
 * and rounded to the nearest. */
static const GripPoint weak_points[] = {
    {0, 0},     {15, 73},   {31, 83},   {46, 88},   {61, 98},   {77, 113},  {92, 120},
    {107, 126}, {121, 135}, {138, 144}, {153, 153}, {204, 184}, {255, 214},
};

static const GripPoint strong_points[] = {
    {0, 0},     {15, 104},  {31, 120},  {46, 134},  {61, 142},  {77, 152},  {92, 162},
    {107, 172}, {121, 179}, {138, 187}, {153, 194}, {204, 218}, {255, 242},
};

static unsigned grip_expected(const GripPoint *points, unsigned level)
{
    if (!level)
        return points[0].given;
    unsigned i = 1;
    while (level > points[i].asked)
        ++i;
    unsigned span = points[i].asked - points[i - 1].asked;
    unsigned rise = points[i].given - points[i - 1].given;
    return points[i - 1].given + ((level - points[i - 1].asked) * rise + span / 2) / span;
}

static void check_grip_levels(void)
{
    /* Every level a host can ask for, on both grips at once. */
    grips_silence();
    grips_enable_rumble(LEFT, true);
    grips_enable_rumble(RIGHT, true);
    for (unsigned level = 0; level <= 255; ++level) {
        const uint8_t asked[SIDES] = {level, level};
        uint8_t out[SIDES][STEP_SAMPLES];
        grips_update(asked, true, false, out);
        if (left != grip_expected(weak_points, level) ||
            right != grip_expected(strong_points, level)) {
            printf("grip level %u: motors are %u, %u\n", level, left, right);
            exit(1);
        }
    }
    grips_silence();
}

enum { WAVE_THRESHOLD = 6 };

/* The duty a TRIGGER_WAVE motor runs at for a rumble level, once it has
 * started: none for a level under 5, otherwise 20% and up to 110% more for
 * the full level, of which the motor takes 90%. */
static unsigned steady_duty(unsigned level)
{
    return level < 5 ? 0 : (20 + level * 110 / 255) * 90 / 100;
}

/* From rest, a step for the grips' rumble levels l and r at the same travel
 * on both triggers, repeated: each trigger takes its own level
 * and 100 more for its first three steps. */
static void expect_duty(uint8_t l, uint8_t r, uint8_t travel, unsigned steps)
{
    const uint8_t rest[SIDES] = {0, 0}, level[SIDES] = {l, r}, at[SIDES] = {travel, travel};
    uint8_t out[SIDES][STEP_SAMPLES];
    triggers_update(rest, at, out);
    for (unsigned step = 0; step < steps; ++step) {
        triggers_update(level, at, out);
        for (Side side = LEFT; side < SIDES; ++side) {
            uint8_t own = level[side];
            unsigned want = travel < WAVE_THRESHOLD ? 0 : steady_duty(own);
            if (want && step < 3)
                want = want + 100 > 255 ? 255 : want + 100;
            if (trigger_duty_now[side] != want || out[side][0] != want || out[side][1] != want) {
                printf("trigger duty for %u, %u at %u, step %u: side %u has %u\n", l, r, travel,
                       step, side, trigger_duty_now[side]);
                exit(1);
            }
        }
    }
}

static void check_trigger_duty(void)
{
    const uint8_t wave[] = {0, GAIN_UNITY, WAVE_THRESHOLD};
    set_channel_mode(HAPTIC_BOTH, TRIGGER_WAVE, wave, sizeof wave);
    for (unsigned level = 0; level <= 255; ++level) {
        expect_duty(level, 0, WAVE_THRESHOLD, 5);
        expect_duty(0, level, 255, 2);
        expect_duty(level, 255 - level, WAVE_THRESHOLD, 2);
        expect_duty(level, level, WAVE_THRESHOLD - 1, 2);
    }
}

static unsigned factory_v2_duty(unsigned level)
{
    return level ? (30 + 60 * level / 255) * 9 / 10 : 0;
}

static void check_direct_duty(void)
{
    const uint8_t wave[] = {0, GAIN_UNITY, 255};
    const uint8_t rest[SIDES] = {0, 0}, full[SIDES] = {255, 255};
    uint8_t out[SIDES][STEP_SAMPLES];
    set_channel_mode(HAPTIC_BOTH, TRIGGER_WAVE, wave, sizeof wave);

    /* Reproduces all 256 factory direct levels, each independently at zero
     * trigger travel, with the original 30 ms nonzero startup boost. */
    for (Side side = LEFT; side < SIDES; ++side)
        for (unsigned level = 0; level <= 255; ++level) {
            uint8_t levels[SIDES] = {0, 0};
            levels[side] = level;
            triggers_update_direct(rest, rest, true, out);
            for (unsigned step = 0; step < 32; ++step) {
                unsigned want = factory_v2_duty(level);
                if (want && step < 30)
                    want += 100;
                triggers_update_direct(levels, rest, true, out);
                assert(trigger_duty_now[side] == want && out[side][0] == want &&
                       out[side][1] == want && !trigger_duty_now[1 - side]);
            }
            triggers_update_direct(rest, rest, true, out);
            assert(!trigger_duty_now[LEFT] && !trigger_duty_now[RIGHT]);
        }

    /* Simultaneous, independent zero and mode-off. */
    const uint8_t levels[SIDES] = {200, 80}, only_right[SIDES] = {0, 80};
    for (unsigned i = 0; i < 31; i++)
        triggers_update_direct(levels, rest, true, out);
    assert(trigger_duty_now[LEFT] == 69 && trigger_duty_now[RIGHT] == 43);
    triggers_update_direct(only_right, rest, true, out);
    assert(trigger_duty_now[LEFT] == 0 && trigger_duty_now[RIGHT] == 43);
    set_channel_mode(HAPTIC_RIGHT, TRIGGER_OFF, NULL, 0);
    triggers_update_direct(only_right, rest, true, out);
    assert(out[RIGHT][0] == SAMPLE_CENTER);
    set_channel_mode(HAPTIC_BOTH, TRIGGER_WAVE, wave, sizeof wave);
    triggers_update_direct(only_right, rest, true, out);
    assert(trigger_duty_now[RIGHT] == 143);  /* new WAVE after OFF */
    triggers_update_direct(rest, rest, true, out);

    /* V2→BA caps remaining boost to the unchanged BA three steps.
     * BA→V2 while already spinning does not start a new 30 ms boost. */
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 181);
    for (unsigned i = 0; i < 3; ++i) {
        triggers_update(full, full, out);
        assert(trigger_duty_now[LEFT] == 217);
    }
    triggers_update(full, full, out);
    assert(trigger_duty_now[LEFT] == 117);
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 81);
    triggers_update_direct(rest, rest, true, out);
    triggers_update(full, rest, out);  /* legacy travel gate */
    assert(!trigger_duty_now[LEFT] && !trigger_duty_now[RIGHT]);
    triggers_update(full, full, out);
    assert(trigger_duty_now[LEFT] == 217);
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 181);
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 181);
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 81);  /* only remaining BA boost, no restart */
    triggers_silence();
    triggers_update_direct(full, rest, true, out);
    assert(trigger_duty_now[LEFT] == 181);
    triggers_update_direct(rest, rest, true, out);
    puts("Factory V2 all 512 levels, 30 ms boost, exact zero, BA source transitions passed");
}

int main(void)
{
    uint16_t size = 0;
    const void *factory = default_audio(&size);
    assert(size == sizeof profile);
    memcpy(&profile, factory, sizeof profile);
    grips_init();
    haptics_init();
    request_haptics_reload(RELOAD_ALL);
    run(10, true);

    check_rumble();
    check_pulses();
    check_inactive();
    check_grip_levels();
    check_trigger_duty();
    check_direct_duty();
    assert(haptic_source_set(HAPTIC_SOURCE_OFF));
    const uint8_t level[SIDES] = {255,255}, travel[SIDES] = {255,255};
    uint8_t out[SIDES][STEP_SAMPLES];
    triggers_update_direct(level, travel, true, out);
    assert(out[LEFT][0] == SAMPLE_CENTER && out[RIGHT][0] == SAMPLE_CENTER);
    controls.mapped.left = 80;
    controls.mapped.right = 160;
    feedback.active = true;
    feedback.direct_triggers = true;
    run(5, true);
    assert(left == grip_expected(weak_points, 80) && right == grip_expected(strong_points, 160));
    haptic_source_set(HAPTIC_SOURCE_AUTO);
    puts("Host rumble, pulses, the long cue, a missing host, the grip levels and the trigger "
         "duty passed");
    return 0;
}
