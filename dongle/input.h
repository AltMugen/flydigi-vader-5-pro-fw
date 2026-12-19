#ifndef F5_INPUT_H
#define F5_INPUT_H
#include "protocol.h"

typedef union {
    u8 raw[36];
    u8 xinput[XINPUT_SIZE];
    XReport pad;
} InputBuffer;
STATIC_ASSERT(input_buffer_size, sizeof(InputBuffer) == 36);

typedef enum { MOTION_IDLE, MOTION_WAIT, MOTION_REPEAT } MotionState;
STATIC_ASSERT(motion_state_size, sizeof(MotionState) == 1);

extern InputBuffer input_buffer;
extern u8 input_ready, dinput_ready, dinput_data[40], stick_resolution;
extern u8 desktop_idle_frames, dirty_groups;
extern u16 input_expiry_ticks;
extern u8 version_reply_needed;
extern MotionState motion_state;

void service_input(void);
void stage_input(void);
int report_changed(const u8 *report, u8 n);
void desktop_timer(void);
void tick_input(void);
void reset_motion(void);
void service_motion(void);

#endif
