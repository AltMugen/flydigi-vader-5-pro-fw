#include "receiver.h"
#include "radio.h"

u8 hid_info[4];

DeviceInfo device_info = {.signature = 0x01020304};
u8 link_code = RF_SYNC;
u16 hold_ticks = 2000;
u8 hop_channels[CHANNEL_COUNT] = DEFAULT_HOPS;
u16 startup_delay = 60000;
u32 pair_id = DEFAULT_PAIR_ID;
