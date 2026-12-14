#ifndef F5_HOPPING_H
#define F5_HOPPING_H

#include "protocol.h"

#define DEFAULT_HOPS {5, 28, 56, 40, 8, 32, 75, 12, 36, 68}
#define DEFAULT_SCAN {28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52}

extern u8 hop_channels[CHANNEL_COUNT] _attribute_aligned_(4);

void reset_channels(void);
void rotate_channel(u8 old);

#endif
