/* Reflected CRC-32. Each input byte holds one nibble. */
#include "update.h"

u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n)
{
    for (int j = 0; j < n; ++j)
        state = (state >> 4) ^ lookup[(state ^ p[j]) & 15];
    return state;
}
