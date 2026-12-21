#ifndef MAIN_MAPPING_CURVE_H
#define MAIN_MAPPING_CURVE_H

#include <stdbool.h>
#include <stdint.h>

/* A curve is a polyline through its start, up to two interior points and its
 * end, so it has at most four nodes and three segments. */
enum {
    CURVE_POINTS_MAX = 2,
    CURVE_NODES_MAX = CURVE_POINTS_MAX + 2,
    CURVE_SEGMENTS_MAX = CURVE_NODES_MAX - 1
};

/* A profile stores curve coordinates as bytes. Each kind of axis widens them
 * to its own range with a shift. On a trigger a byte of 255 means the top of
 * the range, 1023, in every coordinate. On a stick it does so in the x of
 * every node and in the y of the end; the y of the start and of the interior
 * points is only shifted, so 255 there gives 32640 and not 32767. */
enum {
    STICK_LEVEL_SHIFT = 7,
    STICK_LEVEL_FULL = INT16_MAX,
    TRIGGER_LEVEL_SHIFT = 2,
    TRIGGER_LEVEL_FULL = 1023,
    /* The gyro curve takes a rate and gives a stick deflection or a mouse
     * speed. Neither end is rounded up to the top of a range. */
    GYRO_RATE_SHIFT = 4,
    GYRO_RATE_FULL = UINT8_MAX << GYRO_RATE_SHIFT,
    GYRO_LEVEL_FULL = UINT8_MAX << STICK_LEVEL_SHIFT
};

typedef struct {
    uint8_t x, y;
} Point8;

typedef struct {
    uint16_t x, y;
} Point;

typedef struct {
    Point8 start, end;
    uint8_t count;
    Point8 points[CURVE_POINTS_MAX];
    int32_t slope[CURVE_SEGMENTS_MAX]; /* Q16, one for each segment */
} Curve8;

typedef struct {
    Point start, end;
    uint8_t count;
    Point points[CURVE_POINTS_MAX];
    int32_t slope[CURVE_SEGMENTS_MAX]; /* Q16, one for each segment */
} Curve;

_Static_assert(sizeof(Curve8) == 24, "profile curve");

/* A linear curve has no interior points and runs from the origin to the full
 * range of both axes, so its output is its input. */
static inline bool curve_is_linear(const Curve *curve, uint16_t full_x, uint16_t full_y)
{
    return !curve->count && !curve->start.x && !curve->start.y && curve->end.x == full_x &&
           curve->end.y == full_y;
}

static inline bool curve8_is_linear(const Curve8 *curve)
{
    return !curve->count && !curve->start.x && !curve->start.y && curve->end.x == UINT8_MAX &&
           curve->end.y == UINT8_MAX;
}

void calc_slopes8(Curve8 *curve);
void calc_slopes(Curve *curve);
void expand_stick_curve(const Curve8 *raw, Curve *curve);
void expand_trigger_curve(const Curve8 *raw, Curve *curve);
void expand_gyro_curve(const Curve8 *raw, Curve *curve);
void set_gyro_curve(const Curve8 *raw, Curve *curve, unsigned target);
uint16_t eval_curve(uint16_t value, const Curve *curve, bool clamp);
uint8_t eval_feedback(uint8_t value, const Curve8 *curve);

#endif
