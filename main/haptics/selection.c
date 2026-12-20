/* Select the sample and gain for each pair of input ranges. */
#include "motor.h"
#include "base/util.h"
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    uint8_t min_x, max_x, min_y, max_y;
    uint8_t effect, gain;
} EffectRange;

static const EffectRange sustained_effects[21] = {
    {1, 50, 1, 7, 8, 150},      {1, 50, 8, 13, 7, 180},      {1, 50, 14, 19, 0, 180},
    {1, 50, 20, 40, 4, 170},    {1, 50, 41, 70, 5, 150},     {1, 50, 71, 160, 2, 30},
    {1, 50, 161, 255, 3, 50},   {51, 100, 1, 7, 8, 215},     {51, 100, 8, 13, 7, 215},
    {51, 100, 14, 19, 0, 215},  {51, 100, 20, 40, 4, 200},   {51, 100, 41, 70, 5, 200},
    {51, 100, 71, 160, 2, 90},  {51, 100, 161, 255, 3, 70},  {101, 255, 1, 7, 8, 255},
    {101, 255, 8, 13, 7, 255},  {101, 255, 14, 19, 0, 255},  {101, 255, 20, 40, 4, 255},
    {101, 255, 41, 70, 5, 255}, {101, 255, 71, 160, 2, 120}, {101, 255, 161, 255, 3, 100},
};

static const EffectRange short_effects[6] = {
    {1, 90, 1, 100, 1, 190},     {1, 90, 101, 255, 6, 180},  {91, 150, 1, 100, 1, 210},
    {91, 150, 101, 255, 6, 220}, {151, 255, 1, 100, 1, 230}, {151, 255, 101, 255, 6, 255},
};

static const EffectRange *find_range(const EffectRange *ranges, unsigned count, uint8_t x,
                                     uint8_t y)
{
    for (unsigned i = 0; i < count; ++i) {
        const EffectRange *range = &ranges[i];
        if (x >= range->min_x && x <= range->max_x && y >= range->min_y && y <= range->max_y)
            return range;
    }
    return NULL;
}

static bool select_sustained(const EffectRange *range, uint8_t *effect, uint8_t *gain, int *release)
{
    if (!range)
        return false;
    *effect = range->effect;
    *gain = range->gain;
    *release = UINT8_MAX;
    return true;
}

int select_effect(uint8_t side, uint8_t type, uint8_t x, uint8_t y, uint8_t press)
{
    if (side > 2)
        return -1;
    if (type > 1)
        return -2;

    uint8_t effect, gain, sustained;
    int release;
    if (type == 0) {
        const EffectRange *range =
            find_range(sustained_effects, ARRAY_SIZE(sustained_effects), x, y);
        if (!select_sustained(range, &effect, &gain, &release))
            return -3;
        sustained = 1;
    } else {
        const EffectRange *range =
            find_range(short_effects, ARRAY_SIZE(short_effects), x, press ? press : 1);
        if (!range)
            return -3;
        effect = range->effect;
        gain = range->gain;
        release = press > 10 ? press - 10 : 0;
        sustained = 0;
    }

    TriggerProgram program;
    program.type = 0;
    program.press = press;
    program.release = release;
    program.sustained = sustained;
    program.gap = 0;
    program.gain = gain / 4;
    program.start_gain = 64;
    program.end_gain = 64;
    program.effect = effect;
    program.release_effect = UINT8_MAX;

    if (side != 2) {
        load_effect(side, &program);
        return 0;
    }
    load_effect(0, &program);
    load_effect(1, &program);
    return 0;
}
