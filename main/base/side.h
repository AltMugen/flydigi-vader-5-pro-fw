#ifndef MAIN_SIDE_H
#define MAIN_SIDE_H

/* Indexes for what the controller has one of on each side: sticks, triggers,
 * motors. SIDES is the count, for array sizes and loops. */
typedef enum { LEFT, RIGHT, SIDES } Side;

/* The four stick axes, in the order the reports carry them. STICK_AXES is the
 * count. */
typedef enum { AXIS_LX, AXIS_LY, AXIS_RX, AXIS_RY, STICK_AXES } StickAxis;

#endif
