#ifndef F5_LINK_H
#define F5_LINK_H
#include "platform.h"

extern u8 link_established;
extern volatile int idle_time_ms;

void service_radio(void);
void tick_connected(void);

#endif
