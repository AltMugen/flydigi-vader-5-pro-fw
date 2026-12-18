#ifndef MAIN_MAPPING_CURVE_H
#define MAIN_MAPPING_CURVE_H

#include <stdint.h>

typedef struct {
    uint8_t x, y;
} Point8;

typedef struct {
    uint16_t x, y;
} Point;

typedef struct {
    Point8 start, end;
    uint8_t count;
    Point8 points[2];
    int32_t slope[3];
} Curve8;

typedef struct {
    Point start, end;
    uint8_t count;
    Point points[2];
    int32_t slope[3];
} Curve;

_Static_assert(sizeof(Curve8) == 24, "profile curve");
_Static_assert(sizeof(Curve) == 32, "expanded curve");

void reset_curve_filter(void);
void calc_slopes8(Curve8 *curve);
void calc_slopes(Curve *curve);
void expand_stick_curve(const Curve8 *raw, Curve *curve);
void expand_trigger_curve(const Curve8 *raw, Curve *curve);
void expand_motion_curve(const Curve8 *raw, Curve *curve);
void setup_motion_curve(const Curve8 *raw, Curve *curve, unsigned mode);
_Bool valid_curve(const Curve8 *curve);
void read_curve(const uint8_t *data, Curve8 *curve);
uint16_t eval_curve(uint16_t value, const Curve *curve, int clamp);
uint16_t ram_eval_curve(uint16_t value, const Curve *curve, int clamp);
uint8_t ram_eval_feedback(uint8_t value, const Curve8 *curve);

#endif
