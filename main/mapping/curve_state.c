#include "curves.h"

void update_curve_state(int16_t lx, int16_t ly, int16_t rx, int16_t ry,
                        uint16_t lt, uint16_t rt, const GyroAxes *gyro, uint8_t left, uint8_t right,
                        uint8_t local_left, uint8_t local_right, uint32_t time)
{
    axes.lx = lx;
    axes.ly = ly;
    axes.rx = rx;
    axes.ry = ry;
    axes.lt = lt;
    axes.rt = rt;
    if (gyro) {
        axes.gyro.sample.x = gyro->x;
        axes.gyro.sample.y = gyro->y;
    } else {
        axes.gyro.sample.x = 0;
        axes.gyro.sample.y = 0;
    }
    axes.left = left;
    axes.right = right;
    axes.local_left = local_left;
    axes.local_right = local_right;
    axes.time = time;
    curve_tick(&axes);
}
