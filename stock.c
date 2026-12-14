/* Select the EE and EF reports for the shared DMA packet. */
#include "platform.h"
#include "protocol.h"
#include "packet.h"
typedef char check_size[sizeof(Packet) == 40 ? 1 : -1];
extern u8 ef_cache[REPORT_SIZE], ee_cache[REPORT_SIZE], ee_flags;
extern u8 ef_pending;
extern void *memcpy(void *, const void *, unsigned);

FN(ee_copy)
void ee_copy(void)
{
    memcpy(TX_BODY, ee_cache, REPORT_SIZE);
    TX_BODY[4] = ee_flags | 1;
}

FN(has_ef)
u8 has_ef(void)
{
    return ef_pending;
}

FN(clear_ef)
void clear_ef(void)
{
    ef_pending = 0;
}

FN(stage_ef)
void stage_ef(const u8 *p)
{
    memcpy(ef_cache, p, REPORT_SIZE);
    ef_pending = 1;
}

FN(byte_sum)
u8 byte_sum(const u8 *p, unsigned n)
{
    unsigned i;
    u8 sum = 0;
    for (i = 0; i < n; ++i)
        sum += p[i];
    return sum;
}
