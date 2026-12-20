#ifndef MAIN_MAPPING_FORMAT_H
#define MAIN_MAPPING_FORMAT_H

#include <stdint.h>
#include <string.h>

/* XMUL has a 24-byte global header followed by one or more slots.
 * Multi-byte fields can occur at odd offsets after the first layer. */
/* A stored mapping: a four-byte header, then the payload. */
enum {
    MAPPING_CAPACITY = 4096,
    MAPPING_HEADER = 4,
    MAPPING_PAYLOAD = MAPPING_CAPACITY - MAPPING_HEADER,
};

enum {
    XMUL_GLOBAL = 24,
    XMUL_SLOT = 4,
    XMUL_LAYER = 8,
    XMUL_ACTIVATOR = 4,
    XMUL_MACRO = 6,
    XMUL_LAYERS = XMUL_GLOBAL + XMUL_SLOT,
    XMUL_MAPPINGS = XMUL_LAYERS + XMUL_LAYER,
    XMUL_MAX_LAYERS = 4,
    XMUL_MAX_ACTIVATORS = 32,
    XMUL_MAX_BINDINGS = 5,
    XMUL_MAX_MACROS = 16,
    XMUL_MAX_STEPS = 32
};

enum {
    ACTION_BUTTON = 0,
    ACTION_KEY = 1,
    ACTION_MOUSE = 2,
    ACTION_MEDIA = 3,
    ACTION_TURBO = 10,
    ACTION_SHIFT = 20,
    ACTION_LAYER = 21,
    ACTION_MACRO = 30,
    ACTION_MOVE = 40,
    ACTION_SCROLL = 41,
    ACTION_LEFT_STICK = 42,
    ACTION_RIGHT_STICK = 43,
    ACTION_LEFT_TRIGGER = 44,
    ACTION_RIGHT_TRIGGER = 45,
    ACTION_MOTION = 46
};

enum { LEGACY_GYRO = 5, TILT_TO_STICK = 33, STICK_TO_MOUSE, LAYER_MASK, END_MAPPING = 255 };

typedef struct {
    uint8_t mode, key;
} MotionKey;

static inline uint16_t read_u16(const uint8_t *src)
{
    uint16_t value;
    memcpy(&value, src, sizeof value);
    return value;
}

static inline unsigned action_size(unsigned version)
{
    return version >= 8 ? 4 : 3;
}

/* A position in a blob. Every read goes through take(), which hands out
 * bytes only while they lie before the end. */
typedef struct {
    const uint8_t *at, *end;
} Cursor;

static inline Cursor cursor_at(const uint8_t *data, unsigned size)
{
    return (Cursor){data, data + size};
}

static inline const uint8_t *take(Cursor *cursor, unsigned length)
{
    if (cursor->at > cursor->end || (unsigned)(cursor->end - cursor->at) < length)
        return NULL;
    const uint8_t *bytes = cursor->at;
    cursor->at += length;
    return bytes;
}

typedef struct {
    uint8_t id, mode;
    uint16_t activators, macros;
} LayerHeader;

/* A trigger lists only the zones it declares. `zones` is NULL when the
 * count is outside 1 to 4; such a section has no zone records. */
typedef struct {
    uint8_t enabled, count;
    const uint8_t *zones;
} TriggerSection;

/* A stick always carries its mode, its count and room for eight zones. */
typedef struct {
    uint8_t enabled;
    const uint8_t *table;
} StickSection;

typedef struct {
    TriggerSection trigger[2];
    StickSection stick[2];
} ZoneSections;

enum { XMUL_MAX_TRIGGER_ZONES = 4, XMUL_STICK_ZONES = 8 };

/* A layer is its header, the activators, the macros and, from version 7,
 * the zones, in that order. Each of these returns NULL or false when the
 * blob ends inside the record. */
_Bool take_layer(Cursor *cursor, LayerHeader *header);
/* Source, binding count and two unused bytes, then the bindings. */
const uint8_t *take_activator(Cursor *cursor, unsigned version);
/* The six-byte macro header, then the steps. */
const uint8_t *take_macro(Cursor *cursor, unsigned version);
/* `zones` may be NULL to step over the section. */
_Bool take_zones(Cursor *cursor, unsigned version, ZoneSections *zones);

enum { XMUL_TRUNCATED = -4 };

enum { EDIT_BUTTON, EDIT_TURBO, EDIT_STICK };
int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id, uint8_t right_id,
                uint8_t field, uint8_t left, uint8_t right);
int edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t kind,
                 uint8_t target, uint8_t flags);

#endif
