#include "xmul.h"
#include "format.h"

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

#undef READ_BYTE
#undef SKIP_BYTES

enum { BAD_HEADER = -1, NO_SPACE = -2, UNSUPPORTED = -3, BAD_ARGUMENT = -5 };
enum { SCRATCH_SIZE = 2048, CURVE_SIZE = 12, END_MARKER = 255 };

static inline unsigned skip_activators(const uint8_t *data, unsigned size, unsigned offset,
                                       uint16_t count, unsigned stride)
{
    unsigned start = offset;
    for (uint16_t i = 0; i < count; ++i) {
        if (offset + XMUL_ACTIVATOR > size)
            return start;
        offset += XMUL_ACTIVATOR + data[offset + 1] * stride;
        if (offset > size)
            return start;
    }
    return offset;
}

static inline int skip_macros(const uint8_t *data, unsigned size, unsigned *offset,
                              uint16_t count, unsigned stride)
{
    for (unsigned i = 0; i != count; ++i) {
        if (*offset + XMUL_MACRO > size)
            return XMUL_TRUNCATED;
        unsigned length = data[*offset + 4] * stride;
        *offset += length + XMUL_MACRO;
        if (*offset > size)
            return XMUL_TRUNCATED;
    }
    return 0;
}

int find_curves(const uint8_t *data, unsigned size, unsigned *result)
{
    if (size < XMUL_LAYERS || memcmp(data, "XMUL", 4))
        return BAD_HEADER;
    if (data[4] < 6 || data[4] > 10)
        return UNSUPPORTED;
    uint8_t version = data[4];
    unsigned count = data[XMUL_GLOBAL];
    if (__builtin_expect_with_probability(!count, 1, 0.50)) {
        memcpy(result, &(unsigned){XMUL_LAYERS}, sizeof *result);
        return 0;
    }
    unsigned offset = XMUL_LAYERS;
    int stride = action_size(version);
    for (uint8_t i = 0; i < count; ++i) {
        unsigned payload = offset + XMUL_LAYER;
        if (payload > size)
            return XMUL_TRUNCATED;
        uint16_t activators = read_u16(data + offset + 2);
        uint16_t macros = read_u16(data + offset + 4);
        offset = payload;
        unsigned next = skip_activators(data, size, offset, activators, stride + 1);
        if (next == offset && activators)
            return XMUL_TRUNCATED;
        offset = next;
        if (skip_macros(data, size, &offset, macros, stride + 3))
            return XMUL_TRUNCATED;
        if (__builtin_expect_with_probability(version >= 7, 1, 0.40)) {
            int error = skip_zones(data, size, &offset, version);
            if (error)
                return error;
        }
    }
    *result = offset;
    return 0;
}

static inline void write_curve(uint8_t *out, uint8_t id, uint8_t field, uint8_t value)
{
    out[0] = id;
    out[1] = CURVE_SIZE;
    out[2] = field;
    out[3] = 0;
    out[4] = 0;
    out[5] = 255;
    out[6] = value;
    out[7] = 0;
    memset(out + 8, 0, 6);
}

/* Drop the old pair, preserve complete records up to the first terminator,
 * then append both replacements and a fresh terminator. */
static inline unsigned copy_curves(const uint8_t *curves, unsigned available, uint8_t *scratch,
                                   uint8_t left_id, uint8_t right_id, uint8_t field,
                                   uint8_t left, uint8_t right)
{
    unsigned used = 0;
    for (unsigned pos = 0; pos < available && pos + 2 <= available; ) {
        uint8_t id = curves[pos];
        unsigned length = curves[pos + 1];
        if (id == END_MARKER || pos + 2 + length > available)
            break;
        if (id != left_id && id != right_id) {
            if (used + 2 + length > SCRATCH_SIZE)
                return 0;
            memcpy(scratch + used, curves + pos, length + 2);
            used += 2 + length;
        }
        pos += 2 + length;
    }
    if (used + 2 * (CURVE_SIZE + 2) + 2 > SCRATCH_SIZE)
        return 0;
    write_curve(scratch + used, left_id, field, left);
    used += CURVE_SIZE + 2;
    write_curve(scratch + used, right_id, field, right);
    used += CURVE_SIZE + 2;
    scratch[used++] = END_MARKER;
    scratch[used++] = 0;
    return used;
}

int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id,
                uint8_t right_id, uint8_t field, uint8_t left, uint8_t right)
{
    if (!data || !size)
        return BAD_ARGUMENT;
    unsigned offset = 0;
    unsigned original = *size;
    int error = find_curves(data, original, &offset);
    if (error)
        return error;

    uint8_t scratch[SCRATCH_SIZE];
    uint8_t *curves = data + offset;
    unsigned available = offset <= original ? original - offset : 0;
    unsigned used = copy_curves(curves, available, scratch, left_id, right_id, field, left, right);
    if (!used || offset + used > limit)
        return NO_SPACE;
    memcpy(curves, scratch, used);
    *size = offset + used;
    return 0;
}
