#include "mapping/tilt_load.h"
#include "base/util.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include "mapping/tilt.h"
#include <stdbool.h>

/* The motion mappings are a list of records, each a tag, a length and that
 * many bytes. END_MAPPING with no bytes closes the list and the blob. */
typedef struct __attribute__((packed)) {
    uint8_t tag, length;
} RecordHeader;

/* A curve as these records store it: both ends, then up to two points
 * between them, a byte for each coordinate. */
typedef struct __attribute__((packed)) {
    Point8 start, end;
    uint8_t count;
    Point8 points[CURVE_POINTS_MAX];
} StoredCurve;

/* TILT_TO_STICK: the controller's tilt moves a stick. */
typedef struct __attribute__((packed)) {
    uint8_t axis_x, axis_y; /* which of the three axes drives X and Y */
    uint8_t stick;          /* 0 left, 1 right */
    uint8_t invert;         /* bit 0 X, bit 1 Y */
    StoredCurve curve;
    uint8_t key_count; /* keys that gate the mapping; UINT8_MAX: no gate */
    MotionKey keys[2]; /* mode 1 toggles, mode 0 holds */
} StoredTilt;

/* STICK_TO_MOUSE: a stick moves the pointer. */
typedef struct __attribute__((packed)) {
    uint8_t stick;     /* 0 left, 1 right */
    uint8_t exclusive; /* 1: the stick no longer reaches the host */
    StoredCurve curve;
} StoredMouse;

/* LAYER_MASK: the triggers and sticks a layer keeps from the host, as the
 * MASK_ bits of tilt.c. `suppressed` is a subset of `known`. */
typedef struct __attribute__((packed)) {
    uint8_t layer, known, suppressed;
} StoredMask;

_Static_assert(sizeof(StoredCurve) == 9, "stored gyro curve");
_Static_assert(sizeof(StoredTilt) == 18, "tilt record");
_Static_assert(sizeof(StoredMouse) == 11, "mouse record");
_Static_assert(sizeof(StoredMask) == 3, "layer mask record");

enum { MASK_BITS = 15 };

static bool setup_gyro_curve(const uint8_t *data, Curve *curve)
{
    const StoredCurve *stored = (const StoredCurve *)data;
    Curve8 raw = {0};
    if (stored->count > CURVE_POINTS_MAX || stored->start.x >= stored->end.x)
        return false;
    raw.start = stored->start;
    raw.end = stored->end;
    raw.count = stored->count;
    uint8_t previous = raw.start.x;
    for (uint8_t i = 0; i < raw.count; ++i) {
        raw.points[i] = stored->points[i];
        if (raw.points[i].x < previous || raw.points[i].x > raw.end.x)
            return false;
        previous = raw.points[i].x;
    }
    expand_stick_curve(&raw, curve);
    curve->start.y = raw.start.y << 8;
    curve->end.y = raw.end.y << 8;
    if (raw.count)
        curve->points[0].y = raw.points[0].y << 8;
    if (raw.count > 1)
        curve->points[1].y = raw.points[1].y << 8;
    calc_slopes(curve);
    return true;
}

static bool load_tilt(const uint8_t *item, unsigned length, TiltMapping *config)
{
    const StoredTilt *stored = (const StoredTilt *)item;
    if (config->tilt_enabled || length != sizeof *stored || stored->axis_x > 2 ||
        stored->axis_y > 2 || stored->stick > 1 || stored->invert > 3)
        return false;
    config->axis_x = stored->axis_x;
    config->axis_y = stored->axis_y;
    config->stick = stored->stick;
    config->invert = stored->invert;
    if (!setup_gyro_curve((const uint8_t *)&stored->curve, &config->tilt))
        return false;
    config->tilt_enabled = 1;
    if (stored->key_count == UINT8_MAX)
        return true;

    if (stored->key_count > ARRAY_SIZE(stored->keys))
        return false;
    config->gated = 1;
    config->key_count = stored->key_count;
    for (uint8_t i = 0; i < config->key_count; ++i) {
        if (stored->keys[i].mode > 1 || stored->keys[i].key >= KEY_COUNT)
            return false;
        config->toggle[i] = stored->keys[i].mode;
        config->key[i] = stored->keys[i].key;
    }
    return true;
}

static bool load_mouse(const uint8_t *item, unsigned length, TiltMapping *config)
{
    const StoredMouse *stored = (const StoredMouse *)item;
    if (config->mouse_enabled || length != sizeof *stored || stored->stick > 1 ||
        stored->exclusive > 1)
        return false;
    if (!setup_gyro_curve((const uint8_t *)&stored->curve, &config->mouse))
        return false;
    config->mouse_enabled = 1;
    config->mouse_stick = stored->stick;
    config->exclusive = stored->exclusive;
    return true;
}

/* `masked` remembers the layers that already have a mask: a second one for
 * the same layer refuses the blob. */
static bool load_mask(const uint8_t *item, unsigned length, uint8_t layers, bool *masked,
                      TiltMapping *config)
{
    const StoredMask *stored = (const StoredMask *)item;
    if (length != sizeof *stored || stored->layer >= layers ||
        stored->layer >= ARRAY_SIZE(config->suppressed) || stored->known > MASK_BITS ||
        (stored->suppressed & ~stored->known) || masked[stored->layer])
        return false;
    masked[stored->layer] = true;
    config->suppressed[stored->layer] = stored->suppressed;
    return true;
}

/* One of each mapping at most. A record with a tag this does not know is
 * stepped over. */
static bool load_records(const uint8_t *data, uint32_t offset, uint32_t size, uint8_t layers,
                         TiltMapping *config)
{
    bool masked[ARRAY_SIZE(config->suppressed)] = {false};
    for (;;) {
        if (offset >= size || size - offset < sizeof(RecordHeader))
            return false;
        const RecordHeader *header = (const RecordHeader *)(data + offset);
        offset += sizeof *header;
        unsigned length = header->length;
        if (length > size - offset)
            return false;
        const uint8_t *item = data + offset;
        offset += length;

        switch (header->tag) {
            case END_MAPPING:
                return !length && offset == size;
            case TILT_TO_STICK:
                if (!load_tilt(item, length, config))
                    return false;
                break;
            case STICK_TO_MOUSE:
                if (!load_mouse(item, length, config))
                    return false;
                break;
            case LAYER_MASK:
                if (!load_mask(item, length, layers, masked, config))
                    return false;
                break;
            default:
                break;
        }
    }
}

/* Versions without motion mappings load as a mapping with none. */
static bool read_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size,
                               uint32_t version, uint8_t layers, TiltMapping *config)
{
    return !xmul_has_motion_mappings(version) || load_records(data, offset, size, layers, config);
}

bool check_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                         uint8_t layers)
{
    TiltMapping config = {0};
    return read_gyro_mappings(data, offset, size, version, layers, &config);
}

bool load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                        uint8_t layers)
{
    TiltMapping config = {0};
    if (!read_gyro_mappings(data, offset, size, version, layers, &config))
        return false;
    tilt_configure(&config);
    return true;
}
