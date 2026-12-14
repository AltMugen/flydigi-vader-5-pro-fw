/* Stock settings and radio channel tables. */
#include "app.h"

u8 app_config[16], hid_info[4];

u32 defaults[19] = {0, 0x01020304, 8, 14, 13};
u8 scan_data[16] = {28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52};
const u8 hopping[10] = {5, 28, 56, 40, 8, 32, 75, 12, 36, 68};
const u8 scan[15] = {28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52};
