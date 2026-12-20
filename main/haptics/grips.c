/* What the two grip motors are given in a 1 ms step. */
#include "haptics/grips.h"
#include "haptics/units.h"
#include "base/motors.h"
#include "base/util.h"
#include <string.h>

static struct {
    /* The controller's own level for each side, from grips_set_levels(). Not 0:
     * it plays instead of the host's rumble. */
    uint8_t level[SIDES];
    /* The side plays the host's rumble. channels.c sets it with the mode. */
    bool rumble[SIDES];
} grips;

typedef struct {
    uint8_t input, output;
} LevelPoint;

/* What a grip motor is given for the level a host asks for, as points to
 * interpolate between. The left grip takes the weak table, the right one the
 * strong. */
static const LevelPoint weak_levels[13] = {
    {0, 0},     {15, 73},   {31, 83},   {46, 88},   {61, 98},   {77, 113},  {92, 120},
    {107, 126}, {121, 135}, {138, 144}, {153, 153}, {204, 184}, {255, 214},
};

static const LevelPoint strong_levels[13] = {
    {0, 0},     {15, 104},  {31, 120},  {46, 134},  {61, 142},  {77, 152},  {92, 162},
    {107, 172}, {121, 179}, {138, 187}, {153, 194}, {204, 218}, {255, 242},
};

enum { LEVEL_POINTS = ARRAY_SIZE(weak_levels) };
_Static_assert(ARRAY_SIZE(strong_levels) == LEVEL_POINTS, "both grips have as many level points");

/* Not inlined: the emulator test calls it by name. */
__attribute__((noinline)) static uint8_t grip_level(uint8_t side, uint8_t level)
{
    const LevelPoint *curve = side == LEFT ? weak_levels : strong_levels;
    if (!level)
        return curve[0].output;
    for (unsigned i = 1; i < LEVEL_POINTS; ++i) {
        if (level <= curve[i].input) {
            const LevelPoint *a = &curve[i - 1], *b = &curve[i];
            uint16_t span = b->input - a->input;
            uint16_t rise = b->output - a->output;
            uint16_t offset = level - a->input;
            return a->output + (offset * rise + span / 2) / span;
        }
    }
    return curve[LEVEL_POINTS - 1].output;
}

void grips_enable_rumble(Side side, bool enabled)
{
    if (side < SIDES)
        grips.rumble[side] = enabled;
}

void grip_motor_init(void)
{
    grips.level[LEFT] = 0;
    grips.level[RIGHT] = 0;
}

void grips_set_levels(uint8_t left, uint8_t right)
{
    grips.level[LEFT] = left;
    grips.level[RIGHT] = right;
    drive_grips(left, right);
}

void grips_update(const uint8_t rumble[SIDES], bool feedback, bool locked,
                  uint8_t out[SIDES][STEP_SAMPLES])
{
    uint8_t drive[SIDES];
    for (Side side = LEFT; side < SIDES; ++side) {
        uint8_t own = grips.level[side];
        bool direct = feedback && !locked && grips.rumble[side];
        /* A side that neither has a level of its own nor takes the rumble is
         * driven with that level, which is 0. */
        drive[side] = !own && direct ? grip_level(side, rumble[side]) : own;

        /* Report the requested levels even when feedback is locked. */
        uint8_t asked = own ? own : grips.rumble[side] ? rumble[side] : SAMPLE_CENTER;
        memset(out[side], asked, STEP_SAMPLES);
    }
    drive_grips(drive[LEFT], drive[RIGHT]);
}

void silence_grips(void)
{
    grips.level[RIGHT] = 0;
    grips.level[LEFT] = 0;
    drive_grips(0, 0);
}
