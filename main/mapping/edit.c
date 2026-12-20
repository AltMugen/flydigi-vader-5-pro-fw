#include "mapping/edit.h"
#include "base/bytes.h"
#include "mapping/curve.h"
#include "mapping/format.h"
#include "mapping/layer.h"
#include <stdbool.h>

enum { SCRATCH_SIZE = 2048 };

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

const StickDirection stick_directions[STICK_DIRECTIONS] = {
    {ACTION_LEFT_STICK, 0, 127},   /* up */
    {ACTION_LEFT_STICK, 0, -127},  /* down */
    {ACTION_LEFT_STICK, -127, 0},  /* left */
    {ACTION_LEFT_STICK, 127, 0},   /* right */
    {ACTION_RIGHT_STICK, 0, 127},  /* up */
    {ACTION_RIGHT_STICK, 0, -127}, /* down */
    {ACTION_RIGHT_STICK, -127, 0}, /* left */
    {ACTION_RIGHT_STICK, 127, 0},  /* right */
};

/* Where the records of the first layer lie in the blob. */
typedef struct {
    LayerHeader header;
    Cursor activators; /* at the first activator */
    unsigned extras;   /* offset of the macros and zones after the activators */
} FirstLayer;

/* Walks the whole layer, so a layer that the blob cuts short is refused
 * before anything is changed. */
static bool locate_first_layer(const uint8_t *data, unsigned length, unsigned version,
                               FirstLayer *first)
{
    Cursor cursor = cursor_at(data + XMUL_LAYERS, length - XMUL_LAYERS);
    if (!take_layer(&cursor, &first->header))
        return false;
    first->activators = cursor;
    if (!skip_activators(&cursor, &first->header, version))
        return false;
    first->extras = cursor.at - data;
    return skip_extras(&cursor, &first->header, version);
}

/* What an edit has assembled in the scratch buffer. */
typedef struct {
    unsigned used;  /* bytes */
    uint16_t count; /* activators */
} Kept;

/* Copy the activators of every other source. False when they do not fit. */
static bool keep_other_sources(const FirstLayer *first, unsigned version, uint8_t source,
                               Kept *kept)
{
    Cursor cursor = first->activators;
    for (uint16_t i = 0; i < first->header.activators; ++i) {
        const uint8_t *record = take_activator(&cursor, version);
        unsigned bytes = cursor.at - record;
        if (record[0] == source)
            continue;
        if (kept->used + bytes > sizeof scratch)
            return false;
        memcpy(scratch + kept->used, record, bytes);
        kept->used += bytes;
        ++kept->count;
    }
    return true;
}

/* The interval a turbo binding made here gets, in the action's own unit of
 * ten milliseconds. */
enum { TURBO_INTERVAL = 5 };

/* An activator with a single binding that acts while the key is held.
 * `bytes` cuts it short: versions before 8 omit the last action byte. */
static void write_activator(uint8_t *out, unsigned bytes, uint8_t source, EditKind kind,
                            uint8_t target, uint8_t flags)
{
    struct {
        uint8_t source, count, reserved[2];
        BindingAction binding;
    } entry = {.source = source, .count = 1, .binding = {.when = ON_HOLD}};
    Action *action = &entry.binding.action;
    if (kind == EDIT_TURBO) {
        action->type = ACTION_TURBO;
        action->code = target;
        action->value = TURBO_INTERVAL;
    } else if (kind == EDIT_STICK) {
        const StickDirection *direction = &stick_directions[target];
        action->type = direction->type;
        action->x = direction->x;
        action->y = direction->y;
    } else {
        action->type = ACTION_BUTTON;
        action->code = target;
        action->value = flags;
    }
    memcpy(out, &entry, bytes);
}

/* Replace all bindings for one source in the first layer. Preserve the
 * following macro and zone records, then all subsequent layers and curves. */
XmulError edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, EditKind kind,
                       uint8_t target, uint8_t flags)
{
    if (source >= KEY_COUNT)
        return XMUL_BAD_ARGUMENT;
    if (kind == EDIT_STICK && target >= STICK_DIRECTIONS)
        return XMUL_BAD_ARGUMENT;

    unsigned length = *size;
    const XmulHeader *xmul = xmul_open(data, length);
    if (!xmul)
        return XMUL_BAD_HEADER;
    uint8_t version = xmul->version;
    if (!xmul_supported(version) || !xmul->layers)
        return XMUL_UNSUPPORTED;

    FirstLayer first;
    if (!locate_first_layer(data, length, version, &first))
        return XMUL_TRUNCATED;

    Kept kept = {0};
    if (!keep_other_sources(&first, version, source, &kept))
        return XMUL_NO_SPACE;
    unsigned added = XMUL_ACTIVATOR + 1 + action_size(version);
    if (kept.used + added > sizeof scratch)
        return XMUL_NO_SPACE;
    write_activator(scratch + kept.used, added, source, kind, target, flags);
    kept.used += added;
    if (++kept.count > XMUL_MAX_ACTIVATORS)
        return XMUL_NO_SPACE;

    /* Everything after the old activators slides to sit after the new ones:
     * the layer's macros and zones, the other layers and the curves. */
    unsigned moved = length - first.extras;
    unsigned new_size = XMUL_MAPPINGS + kept.used + moved;
    if (new_size > limit)
        return XMUL_NO_SPACE;
    memmove(data + XMUL_MAPPINGS + kept.used, data + first.extras, moved);

    put_le16(data + XMUL_LAYERS + offsetof(XmulLayer, activators), kept.count);
    memcpy(data + XMUL_MAPPINGS, scratch, kept.used);
    *size = new_size;
    return XMUL_OK;
}

/* The curve records start where the last layer ends. */
static XmulError find_curves(const uint8_t *data, unsigned size, unsigned *result)
{
    const XmulHeader *xmul = xmul_open(data, size);
    if (!xmul)
        return XMUL_BAD_HEADER;
    if (!xmul_supported(xmul->version) || !xmul_has_curves(xmul->version))
        return XMUL_UNSUPPORTED;

    Cursor cursor = cursor_at(data + XMUL_LAYERS, size - XMUL_LAYERS);
    for (unsigned i = 0; i < xmul->layers; ++i)
        if (!skip_layer(&cursor, xmul->version))
            return XMUL_TRUNCATED;
    *result = cursor.at - data;
    return XMUL_OK;
}

/* The curves are a list of records, each a tag, a length and that many
 * bytes. A tag of END_MARKER closes the list. */
enum { RECORD_HEADER = 2, END_MARKER = 255 };

/* A curve record of the kind an edit writes, header included. */
typedef struct __attribute__((packed)) {
    uint8_t tag, length;
    uint8_t flags;
    Point8 start, end;
    uint8_t count;
    Point8 points[CURVE_POINTS_MAX];
    uint8_t reserved[2];
} CurveRecord;

_Static_assert(sizeof(CurveRecord) == RECORD_HEADER + 12, "curve record");

/* A straight line from nothing to `value` at full input. */
static inline void write_curve(uint8_t *out, CurveTag tag, uint8_t field, uint8_t value)
{
    CurveRecord record = {
        .tag = tag,
        .length = sizeof record - RECORD_HEADER,
        .flags = field,
        .end = {UINT8_MAX, value},
    };
    memcpy(out, &record, sizeof record);
}

/* Drop the old pair, preserve complete records up to the first terminator,
 * then append both replacements and a fresh terminator. */
static inline unsigned copy_curves(const uint8_t *curves, unsigned available, uint8_t *kept,
                                   CurveTag left_tag, CurveTag right_tag, uint8_t field,
                                   uint8_t left, uint8_t right)
{
    unsigned used = 0;
    for (unsigned pos = 0; pos < available && pos + RECORD_HEADER <= available;) {
        uint8_t tag = curves[pos];
        unsigned bytes = RECORD_HEADER + curves[pos + 1];
        if (tag == END_MARKER || pos + bytes > available)
            break;
        if (tag != left_tag && tag != right_tag) {
            if (used + bytes > SCRATCH_SIZE)
                return 0;
            memcpy(kept + used, curves + pos, bytes);
            used += bytes;
        }
        pos += bytes;
    }
    if (used + 2 * sizeof(CurveRecord) + RECORD_HEADER > SCRATCH_SIZE)
        return 0;
    write_curve(kept + used, left_tag, field, left);
    used += sizeof(CurveRecord);
    write_curve(kept + used, right_tag, field, right);
    used += sizeof(CurveRecord);
    kept[used++] = END_MARKER;
    kept[used++] = 0;
    return used;
}

XmulError edit_curves(uint8_t *data, unsigned *size, unsigned limit, CurveTag left_tag,
                      CurveTag right_tag, uint8_t field, uint8_t left, uint8_t right)
{
    if (!data || !size)
        return XMUL_BAD_ARGUMENT;
    unsigned offset = 0;
    unsigned original = *size;
    XmulError error = find_curves(data, original, &offset);
    if (error)
        return error;

    uint8_t *curves = data + offset;
    unsigned available = offset <= original ? original - offset : 0;
    unsigned used =
        copy_curves(curves, available, scratch, left_tag, right_tag, field, left, right);
    if (!used || offset + used > limit)
        return XMUL_NO_SPACE;
    memcpy(curves, scratch, used);
    *size = offset + used;
    return XMUL_OK;
}
