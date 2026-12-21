#ifndef MAIN_MAPPING_FORMAT_H
#define MAIN_MAPPING_FORMAT_H

#include "mapping/action.h"
#include <stdbool.h>
#include <stddef.h>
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

#define XMUL_MAGIC "XMUL"

/* Why a query or an edit of a blob was refused. The values reach the trace
 * as numbers. */
typedef enum {
    XMUL_OK = 0,
    XMUL_BAD_HEADER = -1,   /* too short for a header, or no magic */
    XMUL_NO_SPACE = -2,     /* the result does not fit the blob or the scratch buffer */
    XMUL_UNSUPPORTED = -3,  /* a version, or a blob, that has nothing to edit */
    XMUL_TRUNCATED = -4,    /* the blob ends inside a record */
    XMUL_BAD_ARGUMENT = -5, /* a key, a direction or a pointer out of range */
} XmulError;

/* The global header and the header of the first slot, as the blob stores
 * them. The firmware does not act on options, hold_ms or policy. */
typedef struct __attribute__((packed)) {
    uint8_t magic[4];
    uint8_t version;         /* XMUL_FIRST_VERSION to XMUL_LAST_VERSION */
    uint8_t version_high[3]; /* zero; only the strict version checks that */
    uint8_t slot_count;
    uint8_t options[3];
    uint16_t hold_ms, double_ms;
    uint8_t policy[4];
    uint8_t reserved[4];
    uint8_t layers; /* in the first slot; none is a mapping that binds nothing */
    uint8_t slot_reserved[3];
} XmulHeader;

_Static_assert(sizeof(XmulHeader) == XMUL_LAYERS, "XMUL header");
_Static_assert(offsetof(XmulHeader, layers) == XMUL_GLOBAL, "XMUL slot");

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

/* The format grew by version. A blob says which one it is in its header, and
 * the readers ask these what that version carries. */
enum {
    XMUL_FIRST_VERSION = 5,
    XMUL_CURVES_VERSION = 6,
    XMUL_ZONES_VERSION = 7,
    XMUL_WIDE_ACTIONS_VERSION = 8,
    XMUL_LAST_VERSION = 10
};

static inline bool xmul_supported(unsigned version)
{
    return version >= XMUL_FIRST_VERSION && version <= XMUL_LAST_VERSION;
}

/* The curve records that follow the layers. */
static inline bool xmul_has_curves(unsigned version)
{
    return version >= XMUL_CURVES_VERSION;
}

/* The trigger and stick zones that end a layer. */
static inline bool xmul_has_zones(unsigned version)
{
    return version >= XMUL_ZONES_VERSION;
}

/* The fourth byte of an action. */
static inline bool xmul_has_wide_actions(unsigned version)
{
    return version >= XMUL_WIDE_ACTIONS_VERSION;
}

/* The tagged motion mappings between the layers and the curves. */
static inline bool xmul_has_motion_mappings(unsigned version)
{
    return version >= XMUL_LAST_VERSION;
}

/* The last version is checked whole before any of it is loaded: one bad
 * action, mapping or curve record refuses the blob. Earlier versions load
 * what they can. */
static inline bool xmul_is_strict(unsigned version)
{
    return version >= XMUL_LAST_VERSION;
}

static inline unsigned action_size(unsigned version)
{
    return xmul_has_wide_actions(version) ? 4 : 3;
}

/* The records that follow the layers, the motion mappings and the curves,
 * each start with this. `length` bytes follow it. */
typedef struct __attribute__((packed)) {
    uint8_t tag, length;
} XmulRecord;

_Static_assert(sizeof(XmulRecord) == 2, "XMUL record");

/* The tags of the curve records that close a blob from version 6 on. Each
 * record is its tag, a length and that many bytes. */
typedef enum {
    CURVE_LEFT_STICK = 1,
    CURVE_RIGHT_STICK,
    CURVE_LT,
    CURVE_RT,
    CURVE_MOTION,
    CURVE_LOCAL_LEFT, /* the motors in the body */
    CURVE_LOCAL_RIGHT,
    CURVE_GRIP_LEFT, /* the motors in the grips */
    CURVE_GRIP_RIGHT
} CurveTag;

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

/* The next `length` bytes as a cursor of their own. */
static inline bool take_part(Cursor *cursor, unsigned length, Cursor *part)
{
    const uint8_t *bytes = take(cursor, length);
    if (!bytes)
        return false;
    *part = cursor_at(bytes, length);
    return true;
}

static inline bool take_u8(Cursor *cursor, uint8_t *value)
{
    const uint8_t *byte = take(cursor, sizeof *value);
    if (!byte)
        return false;
    *value = *byte;
    return true;
}

static inline bool take_u16(Cursor *cursor, uint16_t *value)
{
    const uint8_t *bytes = take(cursor, sizeof *value);
    if (!bytes)
        return false;
    *value = read_u16(bytes);
    return true;
}

/* An action as wide as the version stores it, action_size(). A narrow one
 * leaves the byte it lacks zero. */
bool take_action(Cursor *cursor, unsigned width, Action *action);

/* The header of a layer as the blob stores it. */
typedef struct __attribute__((packed)) {
    uint8_t id, mode;
    uint16_t activators, macros;
    uint8_t reserved[2];
} XmulLayer;

_Static_assert(sizeof(XmulLayer) == XMUL_LAYER, "XMUL layer");

typedef struct {
    uint8_t id, mode;
    uint16_t activators, macros;
} LayerHeader;

/* An activator as the blob stores it. `count` bindings follow, each the
 * event it fires on (ON_HOLD to ON_TOGGLE) and an action. */
typedef struct __attribute__((packed)) {
    uint8_t source; /* the key; one past the last is refused in version 10, skipped before */
    uint8_t count;
    uint8_t reserved[2];
} XmulActivator;

_Static_assert(sizeof(XmulActivator) == XMUL_ACTIVATOR, "XMUL activator");

/* A macro as the blob stores it. `steps` steps follow, each an event
 * (1 press, 0 release), an action and its time in milliseconds. */
typedef struct __attribute__((packed)) {
    uint8_t id, mode;
    uint16_t interval;
    uint8_t steps, flags;
} XmulMacro;

_Static_assert(sizeof(XmulMacro) == XMUL_MACRO, "XMUL macro");

/* A trigger lists only the zones it declares, each a low and a high bound
 * and an action. `zones` is empty when the count is outside 1 to 4; such a
 * section has no zone records. */
typedef struct {
    uint8_t enabled, count;
    Cursor zones;
} TriggerSection;

/* A stick always carries its mode, its count and room for eight zones,
 * each a low and a high bound, a sector and an action. `zones` holds all
 * eight. A stick that is not enabled has none of these. */
typedef struct {
    uint8_t enabled, mode, count;
    Cursor zones;
} StickSection;

typedef struct {
    TriggerSection trigger[2];
    StickSection stick[2];
} ZoneSections;

enum { XMUL_MAX_TRIGGER_ZONES = 4, XMUL_STICK_ZONES = 8 };

/* The header of a blob that is long enough to hold one and starts with the
 * magic, or NULL. The version is not checked. */
const XmulHeader *xmul_open(const uint8_t *data, unsigned size);

/* A layer is its header, the activators, the macros and, from version 7,
 * the zones, in that order. Each of these returns NULL or false when the
 * blob ends inside the record. */
bool take_layer(Cursor *cursor, LayerHeader *header);
/* An activator, and in `bindings` exactly the bytes of its bindings. */
const XmulActivator *open_activator(Cursor *cursor, unsigned version, Cursor *bindings);
/* A macro, and in `steps` exactly the bytes of its steps. */
const XmulMacro *open_macro(Cursor *cursor, unsigned version, Cursor *steps);
/* The same records whole, for the edits, which copy or step over them. */
const uint8_t *take_activator(Cursor *cursor, unsigned version);
const uint8_t *take_macro(Cursor *cursor, unsigned version);
/* `zones` may be NULL to step over the section. */
bool take_zones(Cursor *cursor, unsigned version, ZoneSections *zones);

/* Step over a whole layer. */
bool skip_layer(Cursor *cursor, unsigned version);

#endif
