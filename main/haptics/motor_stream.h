#ifndef MAIN_HAPTICS_MOTOR_STREAM_H
#define MAIN_HAPTICS_MOTOR_STREAM_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* The flags of a stream packet. The low two bits say which trigger the samples
 * are for: STREAM_LEFT and STREAM_RIGHT are LEFT and RIGHT of Side. */
enum {
    STREAM_LEFT = 0,
    STREAM_RIGHT = 1,
    STREAM_BOTH = 2,
    STREAM_SIDE = 0x03,        /* the mask of the three above */
    STREAM_TRIGGERS = 0x04,    /* the packet carries trigger samples */
    STREAM_GRIPS = 0x18,       /* samples for the left and the right grip, a bit each */
    STREAM_INTERPOLATE = 0x80, /* play a midpoint before each sample */
};

enum {
    STREAM_GROUPS = 8,   /* the groups of samples in a packet */
    STREAM_THRESHOLD = 6 /* the travel below which a side is silent, unless it is set */
};

/* One sample for the triggers and one for each grip. */
typedef struct {
    uint8_t trigger, grips[SIDES];
} StreamGroup;

/* A motor stream packet, as the host sends it in command 0x57. */
typedef struct {
    uint8_t flags;
    StreamGroup groups[STREAM_GROUPS];
} StreamPacket;

_Static_assert(sizeof(StreamPacket) == 25, "motor stream packet size");

/* Plays a packet. The trigger samples are queued for the sides that are enabled and
 * that the flags name. The grip samples are not played. */
void motor_stream_play(const StreamPacket *packet);
/* The triggers' travel, which silences a side below its threshold and
 * attenuates it near the end stop. */
void motor_stream_set_inputs(uint8_t lt, uint8_t rt);
void motor_stream_set_thresholds(uint8_t lt, uint8_t rt);
/* left and right are kept from the factory image, unused: the gains of a grip
 * stream, which this firmware does not have. */
void motor_stream_set_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right);
/* Whether a side takes the stream: its channel is in TRIGGER_STREAM. */
void motor_stream_enable(Side side, bool enabled);
/* True from a packet until 50 ms pass without one. */
bool motor_stream_active(void);
/* Ends the stream when its packets have stopped. Once per pass. */
void motor_stream_tick(void);

#endif
