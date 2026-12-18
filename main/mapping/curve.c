#include "curve.h"

void reset_curve_filter(void)
{
}

static inline uint16_t stick_level(uint8_t value)
{
    return value == UINT8_MAX ? INT16_MAX : value << 7;
}

static inline uint16_t trigger_level(uint8_t value)
{
    return value == UINT8_MAX ? 1023 : value << 2;
}

void expand_stick_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = stick_level(raw->start.x);
    curve->start.y = raw->start.y << 7;
    curve->end.y = stick_level(raw->end.y);
    curve->count = raw->count;
    for (uint8_t i = 0; i < raw->count; ++i) {
        curve->points[i].x = stick_level(raw->points[i].x);
        curve->points[i].y = raw->points[i].y << 7;
    }
    curve->end.x = stick_level(raw->end.x);
    calc_slopes(curve);
}

void expand_trigger_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = trigger_level(raw->start.x);
    curve->start.y = trigger_level(raw->start.y);
    curve->end.y = trigger_level(raw->end.y);
    curve->count = raw->count;
    for (uint8_t i = 0; i < raw->count; ++i) {
        curve->points[i].x = trigger_level(raw->points[i].x);
        curve->points[i].y = trigger_level(raw->points[i].y);
    }
    curve->end.x = trigger_level(raw->end.x);
    calc_slopes(curve);
}

void expand_motion_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = raw->start.x << 4;
    curve->count = raw->count;

    unsigned count = raw->count > 2 ? 2 : raw->count;
    for (uint8_t i = 0; i < count; ++i)
        curve->points[i].x = raw->points[i].x << 4;
    curve->end.x = raw->end.x << 4;

    curve->start.y = raw->start.y << 7;
    curve->end.y = raw->end.y << 7;
    for (unsigned i = 0; i < count; ++i)
        curve->points[i].y = raw->points[i].y << 7;
    calc_slopes(curve);
}

static _Bool valid_motion_target(unsigned mode)
{
    if (mode < 1 || mode > 3)
        return 0;
    return 1;
}

void setup_motion_curve(const Curve8 *raw, Curve *curve, unsigned mode)
{
    if (valid_motion_target(mode))
        expand_motion_curve(raw, curve);
}

_Bool valid_curve(const Curve8 *curve)
{
    uint8_t count = curve->count;
    if (count > 2 || curve->start.x >= curve->end.x)
        return 0;
    uint8_t previous = curve->start.x;
    for (uint8_t i = 0; i < 2 && i < count; ++i) {
        uint8_t x = curve->points[i].x;
        if (x < previous || x > curve->end.x)
            return 0;
        previous = x;
    }
    return 1;
}

void read_curve(const uint8_t *data, Curve8 *curve)
{
    curve->start.x = data[0];
    curve->start.y = data[1];
    curve->end.x = data[2];
    curve->end.y = data[3];
    curve->count = data[4];
    if (curve->count > 2)
        curve->count = 2;
    for (uint8_t i = 0; i < 2 && i < curve->count; ++i) {
        curve->points[i].x = data[5 + i * 2];
        curve->points[i].y = data[6 + i * 2];
    }
}
