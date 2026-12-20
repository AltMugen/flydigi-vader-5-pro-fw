#include "diagnostics.h"
#include <string.h>

/* Both optional diagnostic groups implement only the empty status reply. */
static uint8_t empty_status(uint8_t op, uint8_t *out, uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op != 0x10)
        return 0xfe;
    if (capacity < 8)
        return 0xff;
    memset(out, 0, 8);
    *written = 8;
    return 0;
}

uint8_t read_group8(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                    uint8_t capacity, uint8_t *written)
{
    return empty_status(op, out, capacity, written);
}

uint8_t read_group9(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                    uint8_t capacity, uint8_t *written)
{
    return empty_status(op, out, capacity, written);
}
