/* Battery thresholds in millivolts for 0 through 100 percent. */
#include <stdint.h>

const uint16_t discharging_mv[11] = {
    3116, 3193, 3253, 3287, 3322, 3383, 3476, 3528, 3594, 3646, 3800,
};

const uint16_t charging_mv[11] = {
    3200, 3375, 3419, 3444, 3485, 3546, 3613, 3663, 3723, 3749, 3800,
};
