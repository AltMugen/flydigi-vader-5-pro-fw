#ifndef MAIN_STICK_H
#define MAIN_STICK_H

#include "input/rebound.h"
#include <stdint.h>

typedef struct {
    int32_t sum, minimum, maximum;
    uint16_t remaining;
    uint8_t started;
} CenterWindow;

typedef struct {
    uint16_t window;
    int32_t tolerance;
    CenterWindow axis[4];
    int32_t center[4];
    _Bool auto_center;
    uint8_t disabled;
    int32_t minimum[4], maximum[4];
    uint32_t calibrating;
    int32_t low[4], high[4], saved[4];
    uint8_t centered[4];
    int32_t default_range;
    Rebound rebound;
    int16_t previous[4];
    uint16_t lt_min, lt_max, rt_min, rt_max;
    /* Kept from the factory image, unused: follows calibrating and is never read. */
    uint32_t previous_state;
} StickCalibration;

static inline void reset_axis(CenterWindow *axis, uint16_t window)
{
    axis->sum = 0;
    axis->minimum = 0;
    axis->maximum = 0;
    axis->remaining = window;
    axis->started = 0;
}

static inline void reset_windows(StickCalibration *cal)
{
    for (unsigned i = 0; i < 4; ++i)
        reset_axis(&cal->axis[i], cal->window);
}

uint8_t stick_near_center(const StickCalibration *cal, unsigned axis, int32_t value);
void stick_init(StickCalibration *cal);
void stick_load(StickCalibration *cal, const int32_t *minimum, const int32_t *maximum,
                const int32_t *center, uint8_t mask);
void stick_begin(StickCalibration *cal);
void stick_finish(StickCalibration *cal);
void stick_cancel(StickCalibration *cal);
void stick_centered(const StickCalibration *cal, uint8_t *centered);
void stick_auto_center(StickCalibration *cal, uint8_t enabled);
void stick_center_mask(StickCalibration *cal, uint8_t mask);
void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max, uint16_t rt_min,
                  uint16_t rt_max);
void trigger_limits(const StickCalibration *cal, uint16_t *lt_min, uint16_t *lt_max,
                    uint16_t *rt_min, uint16_t *rt_max);
void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum, int32_t *center,
                  int32_t *low, int32_t *high);

#endif
