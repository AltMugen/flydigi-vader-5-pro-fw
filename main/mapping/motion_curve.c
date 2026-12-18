#include "motion.h"
#include <stdlib.h>

int setup_gyro_curve(const uint8_t *data, Curve *curve)
{
    Curve8 raw = {0};
    if (data[4] > 2 || data[0] >= data[2])
        return 0;
    raw.start.x = data[0];
    raw.start.y = data[1];
    raw.end.x = data[2];
    raw.end.y = data[3];
    raw.count = data[4];
    uint8_t previous = raw.start.x;
    for (uint8_t i = 0; i < raw.count; ++i) {
        raw.points[i].x = data[5 + i * 2];
        raw.points[i].y = data[6 + i * 2];
        if (raw.points[i].x < previous || raw.points[i].x > raw.end.x)
            return 0;
        previous = raw.points[i].x;
    }
    expand_stick_curve(&raw, curve);
    curve->start.y = raw.start.y << 8;
    curve->end.y = raw.end.y << 8;
    if (raw.count)
        curve->points[0].y = raw.points[0].y << 8;
    if (raw.count > 1)
        curve->points[1].y = raw.points[1].y << 8;
    calc_slopes(curve);
    return 1;
}

int32_t scale_gyro(const MappingInput *input, uint8_t axis, uint8_t invert)
{
    /* Tilt is absolute, measured against one g on the accelerometer. */
    int value = axis == 0 ? -input->accel[0] : axis == 1 ? input->accel[1] : input->accel[2];
    uint8_t negative = value < 0;
    unsigned level = (unsigned)abs(value) * INT16_MAX / 4096;
    if (level > INT16_MAX)
        level = INT16_MAX;
    int result = 0;
    const Curve *curve = &motion_mapping.tilt;
    if (level && level >= curve->start.x)
        result = (uint32_t)eval_curve(level, curve, 1) * INT16_MAX / (255u << 8);
    return negative != invert ? -result : result;
}
