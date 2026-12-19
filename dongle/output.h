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
} OutputBuffer;

extern OutputBuffer output_data, special_packet;
extern u8 output_frame_length, special_packet_ready, special_output_length;

#endif
