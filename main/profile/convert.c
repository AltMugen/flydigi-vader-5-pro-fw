#include "profile/convert.h"
#include "base/side.h"
#include "mapping/curves.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* First measure the legacy layers. The second pass inserts the missing
 * action fields and analog-zone flags in the destination buffer. */
typedef struct {
    uint8_t *data;
    unsigned size;
    unsigned pos;
    unsigned growth;
    uint8_t version;
    bool emit;
} Converter;

static bool skip(Converter *c, unsigned size)
{
    if (c->size - c->pos < size)
        return false;
    c->pos += size;
    return true;
}

static inline void insert(Converter *c, unsigned size)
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

/* `count` actions, each with bytes before and after it that stay as they are. */
static bool walk_actions(Converter *c, unsigned count, unsigned prefix, unsigned suffix)
{
    unsigned width = action_size(c->version);
    for (unsigned i = 0; i < count; ++i) {
        if (!skip(c, prefix + width))
            return false;
        if (width == 3)
            insert(c, 1);
        if (!skip(c, suffix))
            return false;
    }
    return true;
}

/* The analog zones of a layer: a section for each trigger, then one for each
 * stick. */
enum { ZONE_SECTIONS = 2 * SIDES };

static bool walk_zones(Converter *c)
{
    for (uint8_t section = 0; section < ZONE_SECTIONS; ++section) {
        if (c->size == c->pos)
            return false;
        uint8_t enabled = c->data[c->pos++];
        if (enabled > 1)
            return false;
        if (!enabled)
            continue;
        if (section < SIDES) {
            if (c->pos == c->size)
                return false;
            uint8_t count = c->data[c->pos++];
            if (count > XMUL_MAX_TRIGGER_ZONES || !walk_actions(c, count, 2, 0))
                return false;
        } else {
            /* A stick always stores all of its zones, whatever the count. */
            if (c->size - c->pos < 2)
                return false;
            uint8_t count = c->data[c->pos + 1];
            c->pos += 2;
            if (count > XMUL_STICK_ZONES || !walk_actions(c, XMUL_STICK_ZONES, 3, 0))
                return false;
        }
    }
    return true;
}

static bool walk_layer(Converter *c, uint8_t id)
{
    if (c->size - c->pos < XMUL_LAYER)
        return false;
    const XmulLayer *layer = (const XmulLayer *)(c->data + c->pos);
    if (layer->id != id)
        return false;
    /* Read before anything is inserted: that moves the rest of the blob. */
    uint16_t activators = layer->activators;
    uint16_t macros = layer->macros;
    c->pos += XMUL_LAYER;

    for (uint16_t i = 0; i < activators; ++i) {
        if (c->size - c->pos < XMUL_ACTIVATOR)
            return false;
        uint8_t bindings = ((const XmulActivator *)(c->data + c->pos))->count;
        c->pos += XMUL_ACTIVATOR;
        if (!walk_actions(c, bindings, 1, 0))
            return false;
    }
    for (uint16_t i = 0; i < macros; ++i) {
        if (c->size - c->pos < XMUL_MACRO)
            return false;
        uint8_t steps = ((const XmulMacro *)(c->data + c->pos))->steps;
        c->pos += XMUL_MACRO;
        if (!walk_actions(c, steps, 1, 2))
            return false;
    }

    if (xmul_has_zones(c->version))
        return walk_zones(c);
    insert(c, ZONE_SECTIONS); /* none of them enabled */
    return true;
}

static bool walk_layers(Converter *c)
{
    if (c->size < XMUL_LAYERS)
        return false;
    const XmulHeader *header = (const XmulHeader *)c->data;
    uint8_t layers = header->layers;
    if (header->slot_count != 1 || !layers || layers > XMUL_MAX_LAYERS)
        return false;
    c->pos = XMUL_LAYERS;
    for (uint8_t id = 0; id < layers; ++id)
        if (!walk_layer(c, id))
            return false;
    return true;
}

typedef struct {
    uint8_t tag, length;
    uint8_t axis_x, axis_y, stick, invert;
    uint8_t curve[9], key_count;
    MotionKey keys[2];
} TiltRecord;

_Static_assert(sizeof(TiltRecord) == 20, "XMUL 10 tilt record");
enum { TILT_SIZE = sizeof(TiltRecord) - 2 };

static bool valid_gyro_curve(const uint8_t *curve)
{
    if (curve[0] >= curve[2] || curve[4] > 2)
        return false;

    uint8_t previous = curve[0];
    for (unsigned i = 0; i < curve[4]; ++i) {
        uint8_t x = curve[5 + 2 * i];
        if (previous > x || curve[2] < x)
            return false;
        previous = x;
    }
    return true;
}

/* The sizes the gyro record has had, and where its fields sit. The curve
 * comes first. The shortest record has one gate, the longer ones four. */
enum {
    GYRO_ONE_KEY_SIZE = 15,
    GYRO_KEYS_SIZE = 21,
    GYRO_AXES_SIZE = 23,
    GYRO_MARGIN_SIZE = 24,

    GYRO_FLAGS = 11,  /* bit 0 inverts X, bit 1 Y */
    GYRO_TARGET = 12, /* a GyroTarget */
    GYRO_GATES = 13,  /* a MotionKey each */
    GYRO_AXIS_X = 21,
    GYRO_AXIS_Y = 22
};

/* The tilt record has room for two of the gates, so a gyro record that uses
 * more cannot be converted. */
static bool convert_gates(const MotionKey *gates, unsigned size, TiltRecord *record)
{
    record->keys[0].key = UINT8_MAX;
    record->keys[1].key = UINT8_MAX;
    uint8_t count = 0;
    for (unsigned i = 0; i < size; ++i) {
        MotionKey gate = gates[i];
        if (gate.key == UINT8_MAX)
            continue;
        if (count == 2 || gate.mode > 1 || gate.key >= KEY_COUNT)
            return false;
        record->keys[count] = gate;
        ++count;
    }
    record->key_count = count;
    return true;
}

/* XMUL 10 stores the gyro action as a separate 0x21 record. */
static bool convert_gyro(const uint8_t *gyro, uint8_t length, TiltRecord *record)
{
    uint8_t x = 0, y = 1;
    unsigned flip_x = 0, flip_y = 0;

    /* Legacy profiles number axes from one. Only the long forms select
     * them explicitly. The shorter records use axes 1 and 2. */
    if (length >= GYRO_AXES_SIZE) {
        uint8_t axis_x = gyro[GYRO_AXIS_X], axis_y = gyro[GYRO_AXIS_Y];
        if (axis_x < 1 || axis_x > 3 || axis_y < 1 || axis_y > 3)
            return false;
        x = axis_x - 1;
        y = axis_y - 1;
        flip_x = axis_x != 1;
        flip_y = axis_y == 1;
    }
    if (!valid_gyro_curve(gyro))
        return false;

    memset(record, 0, sizeof(*record));
    record->tag = TILT_TO_STICK;
    record->length = TILT_SIZE;
    record->axis_x = x;
    record->axis_y = y;
    record->invert = (gyro[GYRO_FLAGS] & 3) ^ flip_x ^ (flip_y << 1);
    memcpy(record->curve, gyro, sizeof(record->curve));
    return convert_gates((const MotionKey *)(gyro + GYRO_GATES),
                         length == GYRO_ONE_KEY_SIZE ? 1 : 4, record);
}

/* What follows the layers of a legacy blob. */
typedef struct {
    unsigned gyro;  /* offset of the gyro record */
    uint8_t length; /* of its payload; 0 when there is none */
    bool terminated;
} Records;

/* Each record is an XmulRecord and its bytes. An end tag has to be the last
 * thing in the blob, and may be missing. */
static bool find_records(const uint8_t *source, unsigned length, unsigned pos, Records *found)
{
    Cursor cursor = cursor_at(source + pos, length - pos);
    while (cursor.at < cursor.end) {
        unsigned at = cursor.at - source;
        const XmulRecord *record = (const XmulRecord *)take(&cursor, sizeof(XmulRecord));
        if (!record || !take(&cursor, record->length))
            return false;
        if (record->tag == END_MAPPING) {
            found->terminated = true;
            return !record->length && cursor.at == cursor.end;
        }
        if (record->tag == LEGACY_GYRO) {
            uint8_t size = record->length;
            if (found->length || (size != GYRO_ONE_KEY_SIZE && size != GYRO_KEYS_SIZE &&
                                  size != GYRO_AXES_SIZE && size != GYRO_MARGIN_SIZE))
                return false;
            found->gyro = at;
            found->length = size;
        } else if (record->tag >= TILT_TO_STICK && record->tag <= LAYER_MASK) {
            return false;
        }
    }
    return true;
}

/* Upgrade a copy of the blob where it lies: the tilt record takes the place of
 * the gyro record, then the layers before it grow. */
static void upgrade(uint8_t *data, unsigned length, uint8_t version, const Records *records,
                    const TiltRecord *record)
{
    uint8_t *gyro = data + records->gyro;
    const uint8_t *rest = gyro + 2 + records->length;
    memmove(gyro + sizeof(*record), rest, data + length - rest);
    memcpy(gyro, record, sizeof(*record));

    Converter cursor = {.data = data,
                        .size = length + TILT_SIZE - records->length,
                        .version = version,
                        .emit = true};
    walk_layers(&cursor);
    data[offsetof(XmulHeader, version)] = XMUL_LAST_VERSION;
}

ConvertResult convert_mapping(const uint8_t *source, unsigned length, uint8_t *out,
                              unsigned capacity, unsigned *written)
{
    /* Only the magic and the version are needed to tell whether there is
     * anything to upgrade. walk_layers() asks for the rest of the header. */
    if (!source || !written || length < offsetof(XmulHeader, slot_count))
        return CONVERT_MALFORMED;
    if (memcmp(source, XMUL_MAGIC, sizeof(XMUL_MAGIC) - 1) != 0)
        return CONVERT_MALFORMED;
    uint8_t version = source[offsetof(XmulHeader, version)];
    const uint8_t *high = source + offsetof(XmulHeader, version_high);
    if (high[0] || high[1] || high[2])
        return CONVERT_MALFORMED;
    if (!xmul_has_curves(version) || xmul_has_motion_mappings(version)) {
        *written = length;
        return CONVERT_UNCHANGED;
    }

    Converter cursor = {.data = (uint8_t *)source, .size = length, .version = version};
    Records records = {0};
    if (!walk_layers(&cursor) || !find_records(source, length, cursor.pos, &records))
        return CONVERT_MALFORMED;

    /* Only the tilt-to-stick mode needs upgrading. In other modes even a
     * legacy mapping with no end tag is returned unchanged. */
    const uint8_t *gyro = source + records.gyro + 2;
    if (!records.length || gyro[GYRO_TARGET] != GYRO_TO_LEFT) {
        *written = length;
        return CONVERT_UNCHANGED;
    }
    if (!records.terminated)
        return CONVERT_MALFORMED;

    TiltRecord record;
    if (!convert_gyro(gyro, records.length, &record))
        return CONVERT_BAD_GYRO;

    unsigned needed = length + cursor.growth + TILT_SIZE - records.length;
    if (length > capacity || needed > capacity)
        return CONVERT_NO_ROOM;
    if (out != NULL) {
        memmove(out, source, length);
        upgrade(out, length, version, &records, &record);
    }
    *written = needed;
    return CONVERT_UPGRADED;
}
