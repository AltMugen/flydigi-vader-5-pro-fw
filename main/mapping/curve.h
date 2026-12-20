#ifndef MAIN_MAPPING_CURVE_H
#define MAIN_MAPPING_CURVE_H

#include <stdint.h>

/* A curve is a polyline through its start, up to two interior points and its
 * end, so it has at most four nodes and three segments. */
enum {
    CURVE_POINTS_MAX = 2,
    CURVE_NODES_MAX = CURVE_POINTS_MAX + 2,
    CURVE_SEGMENTS_MAX = CURVE_NODES_MAX - 1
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

void calc_slopes8(Curve8 *curve);
void calc_slopes(Curve *curve);
void expand_stick_curve(const Curve8 *raw, Curve *curve);
void expand_trigger_curve(const Curve8 *raw, Curve *curve);
void expand_motion_curve(const Curve8 *raw, Curve *curve);
void setup_motion_curve(const Curve8 *raw, Curve *curve, unsigned mode);
uint16_t eval_curve(uint16_t value, const Curve *curve, int clamp);
uint8_t eval_feedback(uint8_t value, const Curve8 *curve);

#endif
