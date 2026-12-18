#include "runtime.h"

/* The two trigger lists precede the two fixed-size stick tables. The cursor
 * must remain at the last complete field if a record is truncated. */
#define READ_BYTE(value) do {           \
    if (*offset + 1 > size)             \
        return XMUL_TRUNCATED;          \
    (value) = data[*offset];            \
    ++*offset;                          \
} while (0)

#define SKIP_BYTES(length) do {         \
    if (*offset + (length) > size)      \
        return XMUL_TRUNCATED;          \
    *offset += (length);                \
} while (0)

int skip_zones(const uint8_t *data, unsigned size, unsigned *offset, uint8_t version)
{
    uint8_t left;
    READ_BYTE(left);
    if (left) {
        uint8_t count;
        READ_BYTE(count);
        if (count && count <= 4)
            SKIP_BYTES(count * (action_size(version) + 2));
    }
    uint8_t right;
    READ_BYTE(right);
    if (right) {
        uint8_t count;
        READ_BYTE(count);
        if (count && count <= 4)
            SKIP_BYTES(count * (action_size(version) + 2));
    }
    uint8_t left_stick;
    READ_BYTE(left_stick);
    if (left_stick)
        SKIP_BYTES(version >= 8 ? 58 : 50);
    uint8_t right_stick;
    READ_BYTE(right_stick);
    if (right_stick)
        SKIP_BYTES(version >= 8 ? 58 : 50);
    return 0;
}

void init_zones(ZoneState *zones)
{
    if (zones)
        memset(zones, 0, sizeof *zones);
}

void reset_zones(ZoneState *zones)
{
    if (zones)
        memset(zones, 0, sizeof *zones);
}
