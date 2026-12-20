#ifndef MAIN_REBOUND_H
#define MAIN_REBOUND_H

#include <stdbool.h>
#include <stdint.h>

/* What the filter keeps about one gate, from the crossing that opens it until
 * it ends. All of it is zero while no gate is open. */
typedef struct {
    bool active;
    /* How long the gate has been open, how long the stick has been at rest
     * and how long it has been at the edge of travel. */
    uint16_t held_ms, settled_ms, edge_ms;
    /* The value of held_ms at which the next trace line is due. */
    uint16_t next_log_ms;
    /* The largest radius since the stick last left the center, the same for
     * the excursion before, whether the stick is outside the center now and
     * how many excursions in a row have grown. */
    uint16_t peak, last_peak;
    bool outside;
    uint8_t growth;
    /* The radius of the last sample and the ends of the swing it belongs to.
     * direction is 1 while the radius rises, -1 while it falls and 0 before
     * either is known. */
    uint16_t last_radius, valley, crest;
    int8_t direction;
    /* The time since the last reversal that was larger than noise. */
    uint16_t quiet_ms;
} Gate;

/* One stick as the filter sees it. */
typedef struct {
    /* The sample before this one and the square of its radius. */
    int16_t x, y;
    int32_t radius_sq;
    Gate gate;
    /* What is left of the ramp back to full scale after a gate. */
    uint16_t release_ms;
    /* Kept from the factory image, unused: written while no gate is open and
     * never read. */
    int32_t free_x, free_y;
    /* Axis units per millisecond for this sample and for the one before. */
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
