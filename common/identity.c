/* Both products initialize the ID in the first word of the settings page. */
#include "driver.h"
#include "storage.h"
#include "update.h"

DeviceInfo device_info = {.signature = 0x01020304};

void fill_random(int n, u8 *dst)
{
    int i = 0;
    u32 value = 0;
    for (; i < n; i++) {
        if (!(i & 3))
            value = rand();
        dst[i] = value;
        value >>= 8;
    }
}
