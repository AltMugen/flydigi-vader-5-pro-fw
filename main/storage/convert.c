#include "cache.h"
#include "mapping/format.h"
#include <stdatomic.h>
#include <string.h>

/* First measure the legacy layers. The second pass inserts the missing
 * action fields and analog-zone flags in the destination buffer. */
typedef struct {
    uint8_t *data;
    unsigned size;
    unsigned pos;
    unsigned growth;
    uint8_t version;
    uint8_t emit;
} Cursor;

static int skip(Cursor *c, unsigned size)
{
    if (c->size - c->pos < size)
        return 0;
    c->pos += size;
    return 1;
}

static inline void insert(Cursor *c, unsigned size)
{
    c->growth += size;
    if (c->emit) {
        unsigned pos = c->pos;
        memmove(c->data + pos + size, c->data + pos, c->size - pos);
        memset(c->data + pos, 0, size);
        c->size += size;
        c->pos += size;
    }
}

static int actions(Cursor *c, unsigned count, unsigned prefix, unsigned suffix)
{
    unsigned width = action_size(c->version);
    for (unsigned i = 0; i < count; ++i) {
        if (!skip(c, prefix + width))
            return 0;
        if (width == 3)
            insert(c, 1);
        if (!skip(c, suffix))
            return 0;
    }
    return 1;
}

static uint16_t read16(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

static int layers(Cursor *c)
{
    if (c->size < XMUL_LAYERS || c->data[8] != 1)
        return 0;
    uint8_t layer_count = c->data[XMUL_GLOBAL];
    if (!layer_count || layer_count > 4)
        return 0;
    c->pos = XMUL_LAYERS;

    for (uint8_t i = 0; i < layer_count; ++i) {
        if (c->size - c->pos < XMUL_LAYER)
            return 0;
        if (c->data[c->pos] != i)
            return 0;
        unsigned keys = read16(c->data + c->pos + 2);
        unsigned combos = read16(c->data + c->pos + 4);
        c->pos += XMUL_LAYER;

        for (uint16_t j = 0; j < keys; ++j) {
            if (c->size - c->pos < XMUL_ACTIVATOR)
                return 0;
            uint8_t n = c->data[c->pos + 1];
            c->pos += XMUL_ACTIVATOR;
            if (!actions(c, n, 1, 0))
                return 0;
        }
        for (uint16_t j = 0; j < combos; ++j) {
            if (c->size - c->pos < XMUL_MACRO)
                return 0;
            uint8_t n = c->data[c->pos + 4];
            c->pos += XMUL_MACRO;
            if (!actions(c, n, 1, 2))
                return 0;
        }

        if (c->version < 7) {
            insert(c, 4);
        } else {
            for (uint8_t axis = 0; axis < 4; ++axis) {
                if (c->size == c->pos)
                    return 0;
                uint8_t enabled = c->data[c->pos++];
                if (enabled > 1)
                    return 0;
                if (enabled) {
                    if (axis < 2) {
                        if (c->pos == c->size)
                            return 0;
                        uint8_t count = c->data[c->pos++];
                        if (count > 4 || !actions(c, count, 2, 0))
                            return 0;
                    } else {
                        if (c->size - c->pos < 2)
                            return 0;
                        c->pos += 2;
                        uint8_t count = c->data[c->pos - 1];
                        if (count > 8 || !actions(c, 8, 3, 0))
                            return 0;
                    }
                }
            }
        }
    }
    return 1;
}

typedef struct {
    uint8_t tag, length;
    uint8_t axis_x, axis_y, stick, invert;
    uint8_t curve[9], key_count;
    MotionKey keys[2];
} TiltRecord;

_Static_assert(sizeof(TiltRecord) == 20, "XMUL 10 tilt record");
enum { TILT_SIZE = sizeof(TiltRecord) - 2 };

static int valid_gyro_curve(const uint8_t *curve)
{
    if (__builtin_expect_with_probability(curve[0] >= curve[2], 1, 0.01) ||
        __builtin_expect_with_probability(curve[4] > 2, 1, 0.01))
        return 0;

    uint8_t previous = curve[0];
#pragma GCC unroll 2
    for (unsigned i = 0; i < curve[4]; ++i) {
        uint8_t x = curve[5 + 2 * i];
        if (__builtin_expect(previous > x, 0) || __builtin_expect(curve[2] < x, 0))
            return 0;
        previous = x;
        if (i == 1)
            break;
    }
    return 1;
}

/* XMUL 10 stores the gyro action as a separate 0x21 record. */
static int convert_gyro(const uint8_t *gyro, uint8_t length, TiltRecord *record)
{
    uint8_t x = 0, y = 1;
    unsigned flip_x = 0, flip_y = 0;
    uint8_t bindings = 4;

    /* Legacy profiles number axes from one. Only the long forms select
     * them explicitly. The shorter records use axes 1 and 2. */
    if (__builtin_expect_with_probability(length > 22, 1, 0.3)) {
        uint8_t axis_x = gyro[21], axis_y = gyro[22];
        if (__builtin_expect(axis_x < 1 || axis_x > 3, 0) ||
            __builtin_expect(axis_y < 1 || axis_y > 3, 0))
            return 0;
        x = axis_x - 1;
        y = axis_y - 1;
        flip_x = axis_x != 1;
        flip_y = axis_y == 1;
    } else if (__builtin_expect_with_probability(length == 15, 1, 0.33)) {
        bindings = 1;
    }

    memset(record, 0, sizeof(*record));
    record->axis_x = x;
    record->axis_y = y;
    record->tag = TILT_TO_STICK;
    record->length = TILT_SIZE;
    record->invert = (gyro[11] & 3) ^ flip_x ^ (flip_y << 1);
    memcpy(record->curve, gyro, sizeof(record->curve));
    if (!valid_gyro_curve(gyro))
        return 0;

    /* Keep the original full clear before installing the key list.
     * Otherwise GCC removes the store overlapping key_count. */
    atomic_signal_fence(memory_order_acq_rel);
    record->keys[0].key = 0xff;
    record->keys[1].key = 0xff;
    uint8_t count = 0;
    const uint8_t *end = gyro + bindings * 2;
    for (; gyro != end; gyro += 2) {
        MotionKey binding;
        memcpy(&binding, gyro + 13, sizeof(binding));
        if (binding.key == 0xff)
            continue;
        if (count == 2 || binding.mode > 1 || binding.key > 23)
            return 0;
        record->keys[count] = binding;
        ++count;
    }
    record->key_count = count;
    return 1;
}

int convert_mapping(const uint8_t *source, unsigned length, uint8_t *out, unsigned capacity,
                    unsigned *written)
{
    if (!source || !written || length < 8)
        return -1;
    if (memcmp(source, "XMUL", 4))
        return -1;
    uint8_t version = source[4];
    if (source[5] || source[6] || source[7])
        return -1;
    if (version < 6 || version > 9) {
        *written = length;
        return 0;
    }

    Cursor cursor = {.data = (uint8_t *)source, .size = length, .version = version};
    if (!layers(&cursor))
        return -1;

    unsigned pos = cursor.pos;
    unsigned offset = 0;
    uint8_t size = 0;
    int terminated = 0;
    while (pos < length) {
        if (length - pos < 2)
            return -1;
        uint8_t type = source[pos];
        uint8_t n = source[pos + 1];
        if (n + 2u > length - pos)
            return -1;
        if (type == END_MAPPING) {
            if (n || pos + 2 != length)
                return -1;
            terminated = 1;
            break;
        }
        if (type == LEGACY_GYRO) {
            if (size || (n != 15 && n != 21 && n != 23 && n != 24))
                return -1;
            offset = pos;
            size = n;
        } else if (type >= TILT_TO_STICK && type <= LAYER_MASK) {
            return -1;
        }
        pos += n + 2;
    }

    /* Only the tilt-to-stick mode needs upgrading. In other modes even a
     * legacy mapping with no end tag is returned unchanged. */
    if (!size || source[offset + 14] != 1) {
        *written = length;
        return 0;
    }
    if (!terminated)
        return -1;

    TiltRecord record;
    if (!convert_gyro(source + offset + 2, size, &record))
        return -2;

    unsigned needed = length + cursor.growth + TILT_SIZE - size;
    if (length > capacity || needed > capacity)
        return -3;
    if (out != NULL) {
        memmove(out, source, length);
        memmove(out + offset + sizeof(record), out + offset + 2 + size,
                length - 2 - offset - size);
        memcpy(out + offset, &record, sizeof(record));
        cursor.data = out;
        cursor.size = length + TILT_SIZE - size;
        cursor.growth = 0;
        cursor.emit = 1;
        layers(&cursor);
        out[4] = 10;
    }
    *written = needed;
    return 1;
}
