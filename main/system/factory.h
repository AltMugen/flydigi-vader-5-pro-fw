#ifndef MAIN_FACTORY_H
#define MAIN_FACTORY_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* The state of the factory test, which STAGE_FACTORY runs: what the host's
 * command 0xfa has queued for it, the pointer the gyro moves and whether the
 * reports carry raw axes. factory_test.h carries the test out. */

/* The first byte of command 0xfa. */
typedef enum {
    FACTORY_ENTER,
    FACTORY_EXIT,
    FACTORY_CALIBRATE,
    FACTORY_LED,
    FACTORY_RAW_AXES,
    FACTORY_RESET,
    FACTORY_MODEL,
    FACTORY_MOTORS
} FactoryCommand;

/* The value of FACTORY_CALIBRATE. */
enum { CALIBRATION_BEGIN = 1, CALIBRATION_END = 2 };

/* The strengths of the two grip and the two trigger motors. */
typedef struct {
    uint8_t left, right, lt, rt;
} FactoryMotors;

/* Leaves a command for the next factory_update(). A second one before that
 * replaces the first. */
void factory_queue_command(FactoryCommand command, uint8_t value);
/* Leaves four motor strengths for the next factory_update(). */
void factory_queue_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt);

/* Take out what waits. False, and nothing written, when nothing does. */
bool factory_take_command(FactoryCommand *command, uint8_t *value);
bool factory_take_motors(FactoryMotors *motors);
/* Drops what waits and resets the pointer. */
void factory_clear_queued(void);

/* The pointer the gyro moves while the test runs. Menu turns it on and off.
 * factory_mouse_read() fills in what the caller asks for and returns whether
 * the pointer is on; factory_mouse_active() also asks for STAGE_FACTORY.
 * factory_mouse_update() is a pass of it. */
bool factory_mouse_read(bool *active, int16_t *x, int16_t *y);
bool factory_mouse_active(void);
void factory_mouse_reset(void);
void factory_mouse_update(const Controls *controls);

/* Whether the reports carry the axes as measured. The command that leaves the
 * stage clears it; another way out of the stage does not. */
bool factory_raw_axes(void);
void factory_set_raw_axes(bool enabled);

#endif
