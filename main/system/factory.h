#ifndef MAIN_FACTORY_H
#define MAIN_FACTORY_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* The factory test: what STAGE_FACTORY runs. The host's command 0xfa enters
 * and leaves the stage and queues what the test is to do; the scheduler
 * carries that out in factory_update(). */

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

void factory_init(void);
/* What the stage change calls on the way in and on the way out. */
void factory_enter(void);
void factory_exit(void);
void factory_update(uint16_t elapsed, Inputs *inputs);

/* Leaves a command for the next factory_update(). A second one before that
 * replaces the first. */
void factory_queue_command(FactoryCommand command, uint8_t value);
/* Leaves four motor strengths for the next factory_update(). */
void factory_queue_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt);

/* The pointer the gyro moves while the test runs. Menu turns it on and off.
 * factory_mouse_read() fills in what the caller asks for and returns whether
 * the pointer is on; factory_mouse_active() also asks for STAGE_FACTORY. */
bool factory_mouse_read(bool *active, int16_t *x, int16_t *y);
bool factory_mouse_active(void);
void factory_mouse_reset(void);

/* Whether the reports carry the axes as measured. The command that leaves the
 * stage clears it; another way out of the stage does not. */
bool factory_raw_axes(void);
void factory_set_raw_axes(bool enabled);

#endif
