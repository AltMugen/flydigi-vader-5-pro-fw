#include "receiver.h"

u8 hid_info[4];

DeviceInfo device_info = {.signature = 0x01020304};
u8 link_code = 0xaa;
u16 hold_ticks = 2000;
u8 hop_channels[CHANNEL_COUNT] = {5, 28, 56, 40, 8, 32, 75, 12, 36, 68};
u16 startup_delay = 60000;
u32 pair_id = DEFAULT_PAIR_ID;
