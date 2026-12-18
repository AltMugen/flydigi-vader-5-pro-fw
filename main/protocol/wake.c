#include "wake.h"
#include <string.h>

uint8_t wake_checksum(const uint8_t *data, uint16_t size)
{
    uint8_t sum = 0;
    for (uint16_t i = 0; i < size; ++i)
        sum += data[i];
    return sum;
}

/* The optional peripheral is stubbed out in this build. */
void wake_exchange(const uint8_t *request, uint8_t size, uint8_t *reply,
                   uint8_t capacity, uint32_t timeout)
{
    if (reply && capacity)
        memset(reply, 0, capacity);
}

int send_indication(uint8_t code)
{
    return 1;
}

int indication_available(const void *frame)
{
    return 1;
}

uint8_t peripheral_status(void)
{
    return 0;
}
