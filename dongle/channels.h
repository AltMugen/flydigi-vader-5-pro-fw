#ifndef F5_CHANNELS_H
#define F5_CHANNELS_H
#include "hopping.h"

extern u8 link_code;
extern volatile u8 channel_index;
extern u8 last_request, last_rx_rssi;

void tune(u8 channel);
void update_channel(const u8 *data, u8 n);

#endif
