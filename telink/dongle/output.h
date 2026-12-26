#ifndef F5_OUTPUT_H
#define F5_OUTPUT_H
#include "protocol.h"

typedef struct {
    u8 sync[2], command, low_frequency, high_frequency;
    u8 extra[3], trailer[RF_TRAILER_SIZE];
} RumbleCommand;
STATIC_ASSERT(rumble_size, sizeof(RumbleCommand) == XINPUT_OUTPUT_SIZE + RF_TRAILER_SIZE);

typedef union {
    u8 bytes[40];
    RumbleCommand rumble;
    VibrationRequest vibration;
} OutputBuffer;

extern OutputBuffer output_data, vibration_packet;
extern u8 output_frame_length, vibration_length;
extern volatile u8 vibration_ready;

/* Latest state, at most three actual sends during a 30 ms window. */
enum { V2_SENDS = 3, V2_WINDOW_US = 30000 };
extern volatile u8 vibration_v2, vibration_generation;
extern u32 vibration_started;
void reset_output(void);
void cancel_v2_output(void);
void stop_v2_output(void);

#endif
