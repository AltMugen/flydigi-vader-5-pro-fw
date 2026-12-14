/* Add the selected bytes of a host report modulo 256. */
#include "protocol.h"

_attribute_ram_code_sec_ u8 byte_sum(const u8 *p, unsigned n)
{
    unsigned i;
    u8 sum = 0;
    for (i = 0; i < n; ++i)
        sum += p[i];
    return sum;
}
