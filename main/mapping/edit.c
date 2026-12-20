#include "mapping/edit.h"
#include "mapping/format.h"
#include "mapping/layer.h"
#include <stdbool.h>

enum { BAD_HEADER = -1, NO_SPACE = -2, UNSUPPORTED = -3, BAD_ARGUMENT = -5 };
enum { SCRATCH_SIZE = 2048, CURVE_SIZE = 12, END_MARKER = 255 };

/* Where an edit assembles the records it keeps. Edits run one at a time
 * from the device task, and the buffer is as large as that task's stack. */
static uint8_t scratch[SCRATCH_SIZE];

static bool skip_activators(Cursor *cursor, const LayerHeader *header, unsigned version)
{
    for (uint16_t i = 0; i < header->activators; ++i)
        if (!take_activator(cursor, version))
            return false;
    return true;
}

/* What follows the activators in a layer: its macros and, from version 7, its zones. */
static bool skip_extras(Cursor *cursor, const LayerHeader *header, unsigned version)
{
    for (uint16_t i = 0; i < header->macros; ++i)
        if (!take_macro(cursor, version))
            return false;
    return !xmul_has_zones(version) || take_zones(cursor, version, NULL);
}

static inline int edit_header(const uint8_t *data, unsigned size)
{
    if (size < XMUL_LAYERS || memcmp(data, "XMUL", 4) != 0)
        return BAD_HEADER;
    if (!xmul_supported(data[4]))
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
    Cursor cursor = cursor_at(layer_data, length - XMUL_LAYERS);
    LayerHeader layer_header;
    if (!take_layer(&cursor, &layer_header))
        return XMUL_TRUNCATED;
    Cursor keys = cursor;
    if (!skip_activators(&cursor, &layer_header, version))
        return XMUL_TRUNCATED;
    unsigned start = cursor.at - data;
    if (!skip_extras(&cursor, &layer_header, version))
        return XMUL_TRUNCATED;
    unsigned end = cursor.at - data;

    /* Keep the activators of every other source. */
    unsigned used = 0;
    uint16_t kept = 0;
    for (uint16_t i = 0; i < layer_header.activators; ++i) {
        const uint8_t *record = take_activator(&keys, version);
        unsigned bytes = keys.at - record;
        if (record[0] != source) {
            if (used + bytes > sizeof scratch)
                return NO_SPACE;
            memcpy(scratch + used, record, bytes);
            used += bytes;
            ++kept;
        }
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
    if (!xmul_supported(data[4]) || !xmul_has_curves(data[4]))
        return UNSUPPORTED;
    uint8_t version = data[4];
    uint8_t count = data[XMUL_GLOBAL];
    if (!count) {
        *result = XMUL_LAYERS;
    } else {
        Cursor cursor = cursor_at(data + XMUL_LAYERS, size - XMUL_LAYERS);
        for (int i = 0; i < count; ++i) {
            LayerHeader header;
            if (!take_layer(&cursor, &header) || !skip_activators(&cursor, &header, version) ||
                !skip_extras(&cursor, &header, version))
                return XMUL_TRUNCATED;
        }
        unsigned offset = cursor.at - data;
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
static inline unsigned copy_curves(const uint8_t *curves, unsigned available, uint8_t *kept,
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
            memcpy(kept + used, curves + pos, length + 2);
            used += 2 + length;
        }
        pos += 2 + length;
    }
    if (used + 2 * (CURVE_SIZE + 2) + 2 > SCRATCH_SIZE)
        return 0;
    write_curve(kept + used, left_id, field, left);
    used += CURVE_SIZE + 2;
    write_curve(kept + used, right_id, field, right);
    used += CURVE_SIZE + 2;
    kept[used++] = END_MARKER;
    kept[used++] = 0;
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

    uint8_t *curves = data + offset;
    unsigned available = offset <= original ? original - offset : 0;
    unsigned used = copy_curves(curves, available, scratch, left_id, right_id, field, left, right);
    if (!used || offset + used > limit)
        return NO_SPACE;
    memcpy(curves, scratch, used);
    *size = offset + used;
    return 0;
}
