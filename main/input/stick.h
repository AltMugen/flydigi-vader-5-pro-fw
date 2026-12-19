#ifndef MAIN_STICK_H
#define MAIN_STICK_H

#include <stdint.h>

typedef struct {
    int32_t sum, minimum, maximum;
    uint16_t remaining;
    uint8_t started;
} CenterWindow;

typedef struct {
    int16_t x, y;
    int32_t radius_sq;
    uint16_t active, held_ms, settled_ms, edge_ms;
    uint16_t release_ms, next_log_ms;
    uint16_t peak, last_peak, quiet_ms;
    uint16_t last_radius, valley, crest;
    uint8_t outside, growth;
    int8_t direction;
    int32_t free_x, free_y;
    int32_t speed;
    uint32_t last_speed;
    int32_t crossing_radius, crossing_speed;
} ReboundStick;

typedef struct {
    ReboundStick stick[2];
    int32_t radius_sq[2], active[2], speed[2], crossing_radius[2], crossing_speed[2];
} Rebound;

_Static_assert(sizeof(ReboundStick) == 60 && sizeof(Rebound) == 160, "stick rebound state");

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
void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max,
                  uint16_t rt_min, uint16_t rt_max);
void trigger_limits(const StickCalibration *cal, uint16_t *lt_min, uint16_t *lt_max,
                    uint16_t *rt_min, uint16_t *rt_max);
void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum,
                  int32_t *center, int32_t *low, int32_t *high);
void stick_apply_radius(uint8_t left, uint8_t right, int16_t *axes);

void process_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, uint16_t ms);
void rebound_init(Rebound *rebound);
void rebound_filter(ReboundStick *stick, int16_t *out_x, int16_t *out_y,
                    int32_t *gated, const char *label, uint16_t ms);
void rebound_apply(Rebound *rebound, int16_t *axes, uint16_t ms);
void correct_radius(uint8_t stick, int16_t *x, int16_t *y);
void compensate_left(uint8_t travel, int16_t *x, int16_t *y);
void compensate_right(uint8_t travel, int16_t *x, int16_t *y);
void compensate_sticks(uint8_t left, uint8_t right, int16_t *axes);
void correct_sticks(int16_t *axes);

#endif
