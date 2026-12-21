/* Plays a trigger program: a waveform when the trigger passes a point of its
 * travel, once or for as long as it is held there. */
#include "haptics/player.h"
#include "haptics/units.h"
#include "haptics/waveforms.h"
#include "base/util.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef enum {
    IDLE,    /* nothing plays */
    PLAYING, /* active is being played from index */
    GAP      /* a sustained program waits remaining steps to play again */
} PlayerState;

enum {
    NO_TRAVEL = 255, /* Player.previous before the first step after a load or a reset */
    REST_TRAVEL = 5  /* at or below this travel a trigger is at rest and its player stops */
};

/* One trigger's player. player_load() writes the program, the steps of
 * player_render() the rest. */
typedef struct {
    /* The program. */
    uint8_t press, release, gap;
    bool sustained;
    uint8_t gain, start_gain, end_gain;
    const Waveform *down, *up; /* NULL for an index the program has no waveform for */
    /* What plays now. */
    const Waveform *active;
    PlayerState state;
    uint16_t index, remaining;
    uint8_t level;    /* the gain the samples of active are scaled by */
    uint8_t previous; /* the travel one step ago, for the crossings of a one-shot program */
    bool pressed;     /* a one-shot program went down past press and not yet back up */
    bool engaged;     /* player_latch() reports the trigger as held */
} Player;

static struct {
    Player side[SIDES];
    /* A waveform began in this player_render(), which clears it before it
     * returns. */
    bool started;
} player;

static uint8_t scale(uint8_t level, uint8_t gain)
{
    uint32_t value = (uint32_t)level * gain;
    return value >= (256u << 6) ? 255 : (uint8_t)(value >> 6);
}

static uint8_t clamp(int value)
{
    if (value > 255)
        value = 255;
    else if (value < 0)
        value = 0;
    return (uint8_t)value;
}

static uint8_t interpolate(const Player *p, uint8_t position)
{
    uint16_t offset = position - p->press;
    uint16_t span = p->release - p->press;
    int level = p->start_gain + (p->end_gain - p->start_gain) * offset / span;
    return clamp(level);
}

/* The gain runs from start_gain at the press point to end_gain at the release
 * point. A program without that span plays at start_gain. */
static inline uint8_t gain_at(const Player *p, uint8_t position)
{
    if (p->release <= p->press)
        return p->start_gain;
    return interpolate(p, position);
}

static void play(Player *p, const Waveform *waveform, uint8_t level)
{
    p->active = waveform;
    p->state = PLAYING;
    p->index = 0;
    p->level = level;
}

static const Waveform *nonempty(const Waveform *waveform)
{
    if (!waveform->length)
        return NULL;
    return waveform;
}

static void begin(Player *p, const Waveform *waveform, uint8_t level)
{
    const Waveform *sample = waveform ? nonempty(waveform) : NULL;
    if (sample)
        play(p, sample, level);
}

/* One-shot programs play a separate sample at each threshold crossing.
 *
 * A crossing needs a travel below press one step before, so a program with
 * press 0 is never pressed and plays neither of its waveforms; that includes
 * a short program of player_select() with press 0. The factory image does
 * the same, and the owner kept it: a host that wants a waveform from the
 * first touch uses a sustained program. */
static void update_edges(Player *p, uint8_t position)
{
    if (p->previous == NO_TRAVEL) {
        p->previous = position;
        return;
    }
    uint8_t previous = p->previous;
    p->previous = position;
    if (!p->pressed) {
        if (previous < p->press && position >= p->press) {
            p->pressed = true;
            uint8_t value = scale(p->gain, p->start_gain);
            player.started = true;
            begin(p, p->down, value);
            return;
        }
    } else {
        if (previous > p->release && position <= p->release) {
            p->pressed = false;
            uint8_t value = scale(p->gain, p->end_gain);
            player.started = true;
            begin(p, p->up, value);
            return;
        }
    }
    if (p->state == PLAYING && p->active && p->index >= p->active->length) {
        p->state = IDLE;
        p->active = NULL;
    }
}

static uint8_t next_sample(Player *p)
{
    if (p->state != PLAYING || !p->active)
        return 128;
    if (p->index >= p->active->length) {
        if (!p->sustained) {
            p->state = IDLE;
            p->active = NULL;
            return 128;
        }
        if (p->gap) {
            p->state = GAP;
            p->remaining = p->gap;
            return 128;
        }
        p->index = 0;
    }
    int value = 128 + (p->active->samples[p->index] - 128) * p->level / 64;
    ++p->index;
    return clamp(value);
}

static void stop(Player *p)
{
    p->state = IDLE;
    p->active = NULL;
    p->index = 0;
}

static void clear_loop(Player *p)
{
    stop(p);
    p->remaining = 0;
}

/* A zero result restarts the sample. Outside a gap there is no countdown. */
static int tick_gap(Player *p)
{
    if (p->state != GAP)
        return -1;
    if (p->remaining)
        --p->remaining;
    return p->remaining;
}

static inline void play_loop(Player *p, const Waveform *waveform, uint8_t position, int state,
                             int released)
{
    if (released > 0) {
        clear_loop(p);
    } else if (state < PLAYING || tick_gap(p) == 0) {
        player.started = true;
        play(p, waveform, scale(gain_at(p, position), p->gain));
    }
}

static int below_press(uint8_t position, uint8_t press)
{
    if (position < press)
        return 1;
    return 0;
}

/* Sustained programs use press and release as an inclusive interval.
 * Re-sample the gain when each gap expires. */
static void update_loop(Player *p, uint8_t position)
{
    const Waveform *sample = p->down ? nonempty(p->down) : NULL;
    if (!sample || below_press(position, p->press))
        clear_loop(p);
    else
        play_loop(p, sample, position, p->state, position > p->release);
}

void player_init(void)
{
    Player fresh;
    memset(&fresh, 0, sizeof fresh);
    fresh.previous = NO_TRAVEL;
    player.side[LEFT] = fresh;
    player.side[RIGHT] = fresh;
}

void player_load(Side side, const TriggerProgram *program)
{
    if (side >= SIDES || !program)
        return;
    Player *p = &player.side[side];
    p->press = program->press;
    p->release = program->release;
    p->sustained = program->sustained != 0;
    p->gap = program->gap;
    p->gain = program->gain;
    p->start_gain = program->start_gain;
    p->end_gain = program->end_gain;
    p->down = program->waveform < WAVEFORMS ? &waveforms[program->waveform] : NULL;
    p->up = program->release_waveform < WAVEFORMS ? &waveforms[program->release_waveform] : NULL;
    p->active = NULL;
    p->state = IDLE;
    p->index = 0;
    p->remaining = 0;
    p->previous = NO_TRAVEL;
    p->pressed = false;
    p->engaged = false;
    p->level = GAIN_UNITY;
}

/* Without a release point below press (release 0 or at least press) the
 * trigger lets go RELEASE_HYSTERESIS below press. When press is at most
 * RELEASE_HYSTERESIS there is no travel left below that, and a trigger once
 * held reads 255 until player_reset(), player_init() or player_load(). A
 * sustained program of player_select() with press 0 to RELEASE_HYSTERESIS,
 * or a short one with press 1 to RELEASE_HYSTERESIS, does that. The factory
 * image behaves the same, and the owner kept it: the mapping sees such a
 * trigger as fully pressed, which is what a program that engages at the top
 * of the rest position asks for, and the host ends it by TRIGGER_OFF or
 * another mode. */
uint8_t player_latch(Side side, uint8_t value)
{
    if (side >= SIDES)
        return value;
    Player *p = &player.side[side];
    if (!p->press && !p->release)
        return value;
    if (!p->engaged) {
        if (value < p->press)
            return 0;
        p->engaged = true;
        return 255;
    }
    uint8_t release = p->release;
    if (!release || release >= p->press) {
        if (p->press <= RELEASE_HYSTERESIS)
            return 255;
        release = p->press - RELEASE_HYSTERESIS;
    }
    if (value >= release)
        return 255;
    p->engaged = false;
    return 0;
}

void player_reset(Side side)
{
    if (side >= SIDES)
        return;
    Player *p = &player.side[side];
    clear_loop(p);
    p->previous = NO_TRAVEL;
    p->pressed = false;
    p->engaged = false;
}

static inline void update_player(Player *p, uint8_t position)
{
    if (p->sustained) {
        update_loop(p, position);
        p->level = scale(gain_at(p, position), p->gain);
    } else {
        update_edges(p, position);
    }
}

bool player_render(const uint8_t travel[SIDES], uint8_t out[SIDES][STEP_SAMPLES])
{
    for (Side side = LEFT; side < SIDES; ++side) {
        if (travel[side] <= REST_TRAVEL)
            stop(&player.side[side]);
    }
    for (Side side = LEFT; side < SIDES; ++side)
        update_player(&player.side[side], travel[side]);
    for (unsigned i = 0; i < STEP_SAMPLES; ++i) {
        for (Side side = LEFT; side < SIDES; ++side)
            out[side][i] = next_sample(&player.side[side]);
    }
    bool result = player.started;
    player.started = false;
    return result;
}

/* The type and the side that player_select() takes. */
enum { EFFECT_SUSTAINED, EFFECT_SHORT };
enum { BOTH_SIDES = SIDES }; /* HAPTIC_BOTH */

/* TRIGGER_EFFECT: the waveform and gain for each pair of input ranges. */
typedef struct {
    uint8_t min_x, max_x, min_y, max_y;
    uint8_t waveform, gain;
} WaveformRange;

static const WaveformRange sustained_ranges[21] = {
    {1, 50, 1, 7, 8, 150},      {1, 50, 8, 13, 7, 180},      {1, 50, 14, 19, 0, 180},
    {1, 50, 20, 40, 4, 170},    {1, 50, 41, 70, 5, 150},     {1, 50, 71, 160, 2, 30},
    {1, 50, 161, 255, 3, 50},   {51, 100, 1, 7, 8, 215},     {51, 100, 8, 13, 7, 215},
    {51, 100, 14, 19, 0, 215},  {51, 100, 20, 40, 4, 200},   {51, 100, 41, 70, 5, 200},
    {51, 100, 71, 160, 2, 90},  {51, 100, 161, 255, 3, 70},  {101, 255, 1, 7, 8, 255},
    {101, 255, 8, 13, 7, 255},  {101, 255, 14, 19, 0, 255},  {101, 255, 20, 40, 4, 255},
    {101, 255, 41, 70, 5, 255}, {101, 255, 71, 160, 2, 120}, {101, 255, 161, 255, 3, 100},
};

static const WaveformRange short_ranges[6] = {
    {1, 90, 1, 100, 1, 190},     {1, 90, 101, 255, 6, 180},  {91, 150, 1, 100, 1, 210},
    {91, 150, 101, 255, 6, 220}, {151, 255, 1, 100, 1, 230}, {151, 255, 101, 255, 6, 255},
};

static const WaveformRange *find_range(const WaveformRange *ranges, unsigned count, uint8_t x,
                                       uint8_t y)
{
    for (unsigned i = 0; i < count; ++i) {
        const WaveformRange *range = &ranges[i];
        if (x >= range->min_x && x <= range->max_x && y >= range->min_y && y <= range->max_y)
            return range;
    }
    return NULL;
}

PlayerStatus player_select(uint8_t side, uint8_t type, uint8_t x, uint8_t y, uint8_t press)
{
    if (side > BOTH_SIDES)
        return PLAYER_BAD_SIDE;
    if (type != EFFECT_SUSTAINED && type != EFFECT_SHORT)
        return PLAYER_BAD_TYPE;

    bool sustained = type == EFFECT_SUSTAINED;
    const WaveformRange *range =
        sustained ? find_range(sustained_ranges, ARRAY_SIZE(sustained_ranges), x, y)
                  : find_range(short_ranges, ARRAY_SIZE(short_ranges), x, press ? press : 1);
    if (!range)
        return PLAYER_NO_RANGE;

    uint8_t release = UINT8_MAX;
    if (!sustained)
        release = press > RELEASE_HYSTERESIS ? press - RELEASE_HYSTERESIS : 0;
    const TriggerProgram program = {
        .press = press,
        .release = release,
        .sustained = sustained,
        .gain = range->gain / 4,
        .start_gain = GAIN_UNITY,
        .end_gain = GAIN_UNITY,
        .waveform = range->waveform,
        .release_waveform = UINT8_MAX, /* none */
    };
    if (side == BOTH_SIDES) {
        player_load(LEFT, &program);
        player_load(RIGHT, &program);
    } else {
        player_load(side, &program);
    }
    return PLAYER_OK;
}
