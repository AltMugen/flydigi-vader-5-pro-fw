#ifndef MAIN_STICK_H
#define MAIN_STICK_H

#include <stdint.h>

typedef struct {
    int32_t sum, minimum, maximum;
    uint16_t remaining;
    uint8_t started;
} CenterWindow;

typedef struct {
    uint32_t history[40];
} Rebound;

typedef struct {
    uint16_t window;
    int32_t tolerance;
    CenterWindow axis[4];
    int32_t center[4];
    uint8_t auto_center, disabled;
    int32_t minimum[4], maximum[4];
    uint32_t calibrating;
    int32_t low[4], high[4], saved[4];
    uint8_t centered[4];
    int32_t default_range;
    Rebound rebound;
    uint32_t elapsed[2];
    uint16_t lt_min, lt_max, rt_min, rt_max;
    int32_t previous_state;
} StickCalibration;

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

void rebound_init(Rebound *rebound);
void correct_radius(uint8_t stick, int16_t *x, int16_t *y);
void compensate_left(uint8_t travel, int16_t *x, int16_t *y);
void compensate_right(uint8_t travel, int16_t *x, int16_t *y);
void compensate_sticks(uint8_t left, uint8_t right, int16_t *axes);
void ram_correct_radius(uint8_t stick, int16_t *x, int16_t *y);
void ram_correct_sticks(int16_t *axes);

#endif
