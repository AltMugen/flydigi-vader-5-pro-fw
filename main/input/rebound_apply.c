#include "stick.h"

extern const char left_label[], right_label[];

void rebound_filter(ReboundStick *stick, int16_t *out_x, int16_t *out_y, int32_t *gated,
                    const char *label, uint16_t ms);

void rebound_apply(Rebound *rebound, int16_t *axes, uint16_t ms)
{
    if (!rebound || !axes)
        return;
    int32_t left = 0, right = 0;
    rebound_filter(&rebound->stick[0], axes, axes + 1, &left, left_label, ms);
    rebound_filter(&rebound->stick[1], axes + 2, axes + 3, &right, right_label, ms);
    rebound->radius_sq[0] = rebound->stick[0].radius_sq;
    rebound->radius_sq[1] = rebound->stick[1].radius_sq;
    rebound->active[0] = left;
    rebound->active[1] = right;
    rebound->speed[0] = rebound->stick[0].speed;
    rebound->speed[1] = rebound->stick[1].speed;
    rebound->crossing_radius[0] = rebound->stick[0].crossing_radius;
    rebound->crossing_radius[1] = rebound->stick[1].crossing_radius;
    rebound->crossing_speed[0] = rebound->stick[0].crossing_speed;
    rebound->crossing_speed[1] = rebound->stick[1].crossing_speed;
}
