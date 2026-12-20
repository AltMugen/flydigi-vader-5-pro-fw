#ifndef MAIN_REBOUND_H
#define MAIN_REBOUND_H

#include <stdint.h>

typedef struct {
    int16_t x, y;
    int32_t radius_sq;
    uint16_t active, held_ms, settled_ms, edge_ms;
    uint16_t release_ms, next_log_ms;
    uint16_t peak, last_peak, quiet_ms;
    uint16_t last_radius, valley, crest;
    uint8_t outside, growth;
    int8_t direction;
    /* Kept from the factory image, unused: written while no gate is open and
     * never read. */
    int32_t free_x, free_y;
    int32_t speed;
    uint32_t last_speed;
} ReboundStick;

typedef struct {
    ReboundStick stick[2];
} Rebound;

void rebound_init(Rebound *rebound);

/* Filters one stick in place. label names the stick in the trace and ms is
 * the time since the sample before. */
void rebound_filter(ReboundStick *stick, int16_t *out_x, int16_t *out_y, const char *label,
                    uint16_t ms);

/* Filters both sticks: axes holds LX, LY, RX, RY. */
void rebound_apply(Rebound *rebound, int16_t *axes, uint16_t ms);

#endif
