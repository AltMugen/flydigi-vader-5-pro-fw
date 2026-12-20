#include "xmul.h"
#include "layer.h"

/* The two trigger lists precede the two fixed-size stick tables. The cursor
 * must remain at the last complete field if a record is truncated. */
#define READ_BYTE(value)                                                                           \
    do {                                                                                           \
        if (*offset + 1 > size)                                                                    \
            return XMUL_TRUNCATED;                                                                 \
        (value) = data[*offset];                                                                   \
        ++*offset;                                                                                 \
    } while (0)

#define SKIP_BYTES(length)                                                                         \
    do {                                                                                           \
        if (*offset + (length) > size)                                                             \
            return XMUL_TRUNCATED;                                                                 \
        *offset += (length);                                                                       \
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

static inline int skip_macros(const uint8_t *data, unsigned size, unsigned *offset, uint16_t count,
                              unsigned stride)
{
    for (uint16_t i = 0; i < count; ++i) {
        if (*offset + XMUL_MACRO > size)
            return XMUL_TRUNCATED;
        unsigned length = data[*offset + 4] * stride;
        *offset += length + XMUL_MACRO;
        if (*offset > size)
            return XMUL_TRUNCATED;
    }
    return 0;
}

static inline int edit_header(const uint8_t *data, unsigned size)
{
    if (size < XMUL_LAYERS || memcmp(data, "XMUL", 4) != 0)
        return BAD_HEADER;
    if (data[4] < 5 || data[4] > 10)
        return UNSUPPORTED;
    return 0;
}

static inline int stick_direction(uint8_t direction, uint8_t *type, int8_t *x, int8_t *y)
{
    switch (direction) {
        case 0:
            *type = ACTION_LEFT_STICK;
            *x = 0;
            *y = 127;
            break;
        case 1:
            *type = ACTION_LEFT_STICK;
            *x = 0;
            *y = -127;
            break;
        case 2:
            *type = ACTION_LEFT_STICK;
            *x = -127;
            *y = 0;
            break;
        case 3:
            *type = ACTION_LEFT_STICK;
            *x = 127;
            *y = 0;
            break;
        case 4:
            *type = ACTION_RIGHT_STICK;
            *x = 0;
            *y = 127;
            break;
        case 5:
            *type = ACTION_RIGHT_STICK;
            *x = 0;
            *y = -127;
            break;
        case 6:
            *type = ACTION_RIGHT_STICK;
            *x = -127;
            *y = 0;
            break;
        case 7:
            *type = ACTION_RIGHT_STICK;
            *x = 127;
            *y = 0;
            break;
        default:
            return BAD_ARGUMENT;
    }
    return 0;
}

typedef enum { EXTRAS_FIRST = 1, TAIL_FIRST } MoveOrder;

static MoveOrder move_order(unsigned dest, unsigned src)
{
    if (dest >= src)
        return TAIL_FIRST;
    return EXTRAS_FIRST;
}

static _Bool has_analog_zones(uint8_t version)
{
    if (version >= 7)
        return 1;
    return 0;
}

/* Replace all bindings for one source in the first layer. Preserve the
 * following macro and zone records, then all subsequent layers and curves. */
int edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t kind,
                 uint8_t target, uint8_t flags)
{
    if (source >= KEY_COUNT)
        return BAD_ARGUMENT;
    uint8_t type = 0;
    int8_t x = 0, y = 0;
    if (kind == EDIT_STICK && stick_direction(target, &type, &x, &y))
        return BAD_ARGUMENT;

    unsigned length = *size;
    int error = edit_header(data, length);
    if (error)
        return error;
    uint8_t version = data[4];
    if (!data[XMUL_GLOBAL])
        return UNSUPPORTED;
    if (length < XMUL_MAPPINGS)
        return XMUL_TRUNCATED;

    unsigned stride = action_size(version);
    const uint8_t *layer_data = data + XMUL_LAYERS;
    uint16_t count = layer_data[2] | layer_data[3] << 8;
    uint16_t macros = layer_data[4] | layer_data[5] << 8;
    unsigned start = skip_activators(data, length, XMUL_MAPPINGS, count, stride + 1);
    if (count && start == XMUL_MAPPINGS)
        return XMUL_TRUNCATED;

    unsigned cursor = start;
    error = skip_macros(data, length, &cursor, macros, stride + 3);
    if (error)
        return error;
    if (version >= 7) {
        error = skip_zones(data, length, &cursor, version);
        if (error)
            return error;
    }

    unsigned end = cursor;
    uint8_t scratch[SCRATCH_SIZE];
    unsigned offset = XMUL_MAPPINGS;
    unsigned used = 0;
    uint16_t kept = 0;
    for (uint16_t i = 0; i < count; ++i) {
        if (offset + XMUL_ACTIVATOR > length)
            return XMUL_TRUNCATED;
        const uint8_t *record = &data[offset];
        uint8_t id = record[0];
        unsigned bytes = XMUL_ACTIVATOR + record[1] * (stride + 1);
        if (offset + bytes > length)
            return XMUL_TRUNCATED;
        if (id != source) {
            if (used + bytes > sizeof scratch)
                return NO_SPACE;
            memcpy(scratch + used, record, bytes);
            used += bytes;
            ++kept;
        }
        offset += bytes;
    }

    /* A single hold binding. Versions before 8 omit the last action byte. */
    struct {
        uint8_t source, count, reserved[2];
        BindingAction binding;
    } entry;
    entry.source = source;
    entry.count = 1;
    entry.reserved[0] = 0;
    entry.reserved[1] = 0;
    entry.binding.when = ON_HOLD;
    if (kind == EDIT_TURBO) {
        entry.binding.action.type = ACTION_TURBO;
        entry.binding.action.code = target;
        entry.binding.action.value = 5;
        if (stride == 4)
            entry.binding.action.extra = 0;
    } else if (kind == EDIT_STICK) {
        entry.binding.action.type = type;
        entry.binding.action.x = x;
        entry.binding.action.y = y;
        if (stride == 4)
            entry.binding.action.extra = 0;
    } else {
        entry.binding.action.type = ACTION_BUTTON;
        entry.binding.action.code = target;
        entry.binding.action.value = flags;
        if (stride == 4)
            entry.binding.action.extra = 0;
    }

    int bytes = (int)(XMUL_ACTIVATOR + 1 + stride);
    if (used + bytes > sizeof scratch)
        return NO_SPACE;
    memcpy(scratch + used, &entry, bytes);
    used += bytes;
    ++kept;
    if (kept > XMUL_MAX_ACTIVATORS)
        return NO_SPACE;

    /* The first layer ends with its macros and optional zones. */
    unsigned rest = length - end;
    unsigned extras = end - start;
    unsigned new_size = XMUL_MAPPINGS + used + extras + rest;
    if (new_size > limit)
        return NO_SPACE;

    uint8_t active = kept;
    uint8_t header[XMUL_LAYER];
    memcpy(header, layer_data, sizeof header);

    unsigned new_start = XMUL_MAPPINGS + used;
    unsigned new_end = new_start + extras;
    if (new_end > new_size)
        return XMUL_TRUNCATED;

    /* Preserve both spans when they slide in the same buffer. Move the
     * macros and zones first when shifting left, the tail first otherwise. */
    if (!extras) {
        memmove(data + new_end, data + end, rest);
    } else {
        if (end > length)
            return XMUL_TRUNCATED;
        if (move_order(new_end, end) == EXTRAS_FIRST) {
            memmove(data + new_start, data + start, extras);
            memmove(data + new_end, data + end, rest);
        } else {
            memmove(data + new_end, data + end, rest);
            memmove(data + new_start, data + start, extras);
        }
    }

    header[2] = active;
    header[3] = 0;
    memcpy(data + XMUL_LAYERS, header, sizeof header);
    memcpy(data + XMUL_MAPPINGS, scratch, used);
    *size = new_size;
    return 0;
}

static int find_curves(const uint8_t *data, unsigned size, unsigned *result)
{
    if (size < XMUL_LAYERS || memcmp(data, "XMUL", 4) != 0)
        return BAD_HEADER;
    if (data[4] < 6 || data[4] > 10)
        return UNSUPPORTED;
    uint8_t version = data[4];
    uint8_t count = data[XMUL_GLOBAL];
    if (!count) {
        *result = XMUL_LAYERS;
    } else {
        unsigned offset = XMUL_LAYERS;
        int stride = (int)action_size(version);
        for (int i = 0; i < count; ++i) {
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
            if (has_analog_zones(version)) {
                int error = skip_zones(data, size, &offset, version);
                if (error)
                    return error;
            }
        }
        *result = offset;
    }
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
                                   uint8_t left_id, uint8_t right_id, uint8_t field, uint8_t left,
                                   uint8_t right)
{
    unsigned used = 0;
    for (unsigned pos = 0; pos < available && pos + 2 <= available;) {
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

int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id, uint8_t right_id,
                uint8_t field, uint8_t left, uint8_t right)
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
