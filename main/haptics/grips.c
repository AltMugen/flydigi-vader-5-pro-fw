#include "motor.h"
#include "stream.h"
#include "base/motors.h"
#include "base/util.h"
#include <stdbool.h>
#include <stddef.h>

uint8_t left_level, right_level;
uint8_t grip_modes[2];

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

static uint8_t grip_level(uint8_t side, uint8_t level)
{
    const LevelPoint *curve = side == 0 ? weak_levels : strong_levels;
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

void set_grip_mode(uint8_t side, uint8_t mode)
{
    if (side < 2)
        grip_modes[side] = mode;
}

void grip_motor_init(void)
{
    left_level = 0;
    right_level = 0;
}

void set_grip_levels(uint8_t left, uint8_t right)
{
    left_level = left;
    right_level = right;
    drive_grips(left, right);
}

static uint8_t direct_level(uint8_t side, uint8_t value, bool active, bool override, uint8_t level)
{
    return !override && active ? grip_level(side, value) : level;
}

static uint8_t rumble_enabled(uint8_t side)
{
    if (grip_modes[side] == 1)
        return 1;
    return 0;
}

static void drive_feedback(uint8_t left, uint8_t right, uint8_t use_l, uint8_t use_r,
                           uint8_t left_override, uint8_t right_override)
{
    uint8_t l = direct_level(0, left, use_l, left_override, left_level);
    uint8_t r = direct_level(1, right, use_r, right_override, right_level);

    if (left_override || right_override || use_l || use_r)
        drive_grips(l, r);
    else
        drive_grips(0, 0);
}

void update_grips(uint8_t left, uint8_t right, uint8_t feedback, uint8_t locked, uint8_t *left_out,
                  uint8_t *right_out)
{
    bool rumble_l = rumble_enabled(0);
    bool rumble_r = rumble_enabled(1);
    uint8_t left_override = 0, right_override = 0;

    if (left_level)
        left_override = 1;
    if (right_level)
        right_override = 1;

    uint8_t use_l = feedback && !locked && rumble_l;
    uint8_t use_r = feedback && !locked && rumble_r;
    drive_feedback(left, right, use_l, use_r, left_override, right_override);

    /* Report the requested levels even when feedback is locked. */
    left_out[0] = left_out[1] = left_override ? left_level : rumble_l ? left : 128;
    right_out[0] = right_out[1] = right_override ? right_level : rumble_r ? right : 128;
}

void silence_grips(void)
{
    right_level = 0;
    left_level = 0;
    drive_grips(0, 0);
}
