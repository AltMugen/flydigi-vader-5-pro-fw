#ifndef MAIN_CALIBRATION_SESSION_H
#define MAIN_CALIBRATION_SESSION_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* Which controls have shown enough travel during a session, one bit each.
 * The axes come in the order of the sticks array: bit n is axis n. */
typedef enum {
    COVERED_LX = 1 << 0,
    COVERED_LY = 1 << 1,
    COVERED_RX = 1 << 2,
    COVERED_RY = 1 << 3,
    COVERED_LT = 1 << 4,
    COVERED_RT = 1 << 5,
    COVERED_ALL = 0x3f
} Coverage;

void calibration_session_init(void);
bool calibration_active(void);

/* Each of these asks for something that the next pass carries out.
 * request_calibration() begins a user's session, or ends and accepts the
 * one that is running. */
void request_calibration(void);
void request_calibration_end(void);
void request_factory_calibration(void);
void request_factory_end(void);
void request_calibration_cancel(void);

/* The two steps of a session in each pass. The requests come first, so that
 * the axes are updated knowing whether a session runs; tracking comes after
 * them. It follows the travel of the controls, with raw NULL when there is no
 * sample, and cancels a session that nobody ends. */
void calibration_handle_requests(void);
void calibration_track(uint16_t ms, const RawAxes *raw);

#endif
