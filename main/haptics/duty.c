#include "motor.h"

static uint8_t boost[2], running[2];

uint8_t trigger_duty(uint8_t side, uint8_t left, uint8_t right, uint8_t value, uint8_t threshold)
{
    uint8_t level = left;
    if (side) {
        if (right)
            level = right;
    } else if (!level) {
        level = right;
    }
    if (side > 1 || level < 5 || value < threshold)
        return 0;
    uint32_t duty = 20 + level * 110 / 255;
    return duty * 90 / 100;
}

uint8_t filter_duty(uint8_t side, uint8_t duty)
{
    if (side > 1)
        return 0;
    if (duty) {
        if (!running[side]) {
            running[side] = 1;
            boost[side] = 3;
        }
        if (boost[side]) {
            --boost[side];
            uint16_t value = duty + 100;
            if (value > 255)
                return 255;
            return value;
        }
        return duty;
    } else {
        boost[side] = 0;
        running[side] = 0;
        return 0;
    }
}
