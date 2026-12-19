/* Both products initialize the ID in the first word of the settings page. */
#include "driver.h"
#include "storage.h"
#include "update.h"

enum { DEVICE_SIGNATURE = 0x01020304 };

DeviceInfo device_info = {.signature = DEVICE_SIGNATURE};

void fill_random(int n, u8 *dst)
{
    u32 value = 0;
    for (int i = 0; i < n; i++) {
        if (!(i & 3))
            value = rand();
        dst[i] = value;
        value >>= 8;
    }
}
