/* CRC-16 for the index and payload of one vendor update block. */
#include "update.h"

u32 crc16(const u8 *p, int n)
{
    u16 taps[2] = {0, 0xa001};
    u32 result = 0xffff;
    for (int i = n; i > 0; --i) {
        u32 byte = *p++;
        for (int j = 0; j < 8; j++) {
            result = (result >> 1) ^ taps[(result ^ byte) & 1];
            byte >>= 1;
        }
    }
    return result;
}
