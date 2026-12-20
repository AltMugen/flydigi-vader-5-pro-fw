#include "profile/records.h"
#include "base/util.h"
#include "lighting/record.h"
#include "lighting/presets.h"
#include "profile/defaults.h"
#include "storage/keys.h"
#include "storage/records.h"
#include "system/device.h"
#include <stdbool.h>
#include <string.h>

typedef const void *(*DefaultGetter)(uint16_t *size);

/* How much read_named() must return for the stored record to be used. */
typedef enum {
    STORED_NEVER,    /* not loaded through load_record() */
    STORED_WHOLE,    /* exactly the size asked for */
    STORED_AT_LEAST, /* the size asked for or more */
    STORED_ANY,      /* anything: a lighting record can be shorter than the current schema */
} StoredRule;

/* What save_record() needs before it writes. */
typedef enum {
    SAVE_REFUSED,  /* not saved through save_record() */
    SAVE_DATA,     /* a buffer */
    SAVE_NONEMPTY, /* a buffer and a size above zero */
} SaveRule;

/* The records by what they hold: each kind has its own default, its own rule
 * for a missing or short record and its own statuses for a refused save. */
typedef struct {
    uint8_t first, last;    /* RecordId, inclusive */
    DefaultGetter fallback; /* NULL: the default is all zeros */
    StoredRule stored;
    uint8_t size; /* the only size accepted, or 0 for any */
    SaveRule save;
    RecordStatus refused; /* save_record(): the arguments fail the rule */
    RecordStatus failed;  /* save_record(): the write failed */
} RecordRule;

static const void *default_model_lighting(uint16_t *size)
{
    return default_lighting(device_info()->model, size);
}

/* clang-format off */
static const RecordRule rules[] = {
    {.first = KEY_STICKS, .last = KEY_IMU,
     .stored = STORED_WHOLE,
     .save = SAVE_NONEMPTY, .refused = RECORD_EMPTY_CALIBRATION, .failed = RECORD_WRITE_FAILED},
    /* Mappings use their own storage path. */
    {.first = KEY_MAPPING, .last = KEY_LIGHTING - 1, .fallback = default_mapping,
     .stored = STORED_NEVER,
     .save = SAVE_REFUSED, .refused = RECORD_NOT_SAVED},
    {.first = KEY_LIGHTING, .last = KEY_SLOT - 1, .fallback = default_model_lighting,
     .stored = STORED_ANY,
     .save = SAVE_NONEMPTY, .refused = RECORD_EMPTY_LIGHTING, .failed = RECORD_LIGHTING_FAILED},
    {.first = KEY_SLOT, .last = KEY_SLOT, .fallback = default_slot,
     .stored = STORED_WHOLE, .size = sizeof(uint8_t),
     .save = SAVE_DATA, .refused = RECORD_INVALID, .failed = RECORD_WRITE_FAILED},
    {.first = KEY_AUDIO, .last = KEY_MODE - 1, .fallback = default_audio,
     .stored = STORED_WHOLE,
     .save = SAVE_DATA, .refused = RECORD_INVALID, .failed = RECORD_WRITE_FAILED},
    {.first = KEY_MODE, .last = KEY_MODE, .fallback = default_mode,
     .stored = STORED_WHOLE,
     .save = SAVE_DATA, .refused = RECORD_INVALID, .failed = RECORD_WRITE_FAILED},
    {.first = KEY_GLOBAL, .last = KEY_GLOBAL, .fallback = default_global,
     .stored = STORED_AT_LEAST,
     .save = SAVE_DATA, .refused = RECORD_INVALID, .failed = RECORD_WRITE_FAILED},
    {.first = KEY_FACTORY_STICKS, .last = KEY_FACTORY_STICKS,
     .stored = STORED_WHOLE,
     .save = SAVE_NONEMPTY, .refused = RECORD_EMPTY_CALIBRATION, .failed = RECORD_WRITE_FAILED},
};
/* clang-format on */

/* An index outside the table resets to zeros and is neither loaded nor saved. */
static const RecordRule unlisted = {
    .stored = STORED_NEVER,
    .save = SAVE_REFUSED,
    .refused = RECORD_INVALID,
};

static const RecordRule *rule_for(uint8_t index)
{
    for (unsigned i = 0; i < ARRAY_SIZE(rules); ++i) {
        if (index >= rules[i].first && index <= rules[i].last)
            return &rules[i];
    }
    return &unlisted;
}

static void copy_default(void *out, uint16_t capacity, DefaultGetter get)
{
    uint16_t size = 0;
    const void *data = get ? get(&size) : NULL;
    /* A fallback is either copied in full and padded or discarded. */
    if (!data || !size || size > capacity) {
        memset(out, 0, capacity);
        return;
    }
    memcpy(out, data, size);
    memset((uint8_t *)out + size, 0, capacity - size);
}

RecordStatus reset_record(uint8_t index, void *out, uint16_t size)
{
    if (!out)
        return RECORD_UNKNOWN;
    copy_default(out, size, rule_for(index)->fallback);
    return RECORD_OK;
}

static bool stored_enough(StoredRule rule, uint16_t stored, uint16_t size)
{
    switch (rule) {
        case STORED_WHOLE:
            return stored == size;
        case STORED_AT_LEAST:
            return stored >= size;
        case STORED_ANY:
            return stored != 0;
        default:
            return false;
    }
}

RecordStatus load_record(uint8_t index, void *out, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key || !out)
        return RECORD_UNKNOWN;
    const RecordRule *rule = rule_for(index);
    if (rule->stored == STORED_NEVER || (rule->size && size != rule->size))
        return RECORD_NOT_LOADED;
    if (stored_enough(rule->stored, read_named(key->name, out, size), size))
        return RECORD_OK;
    copy_default(out, size, rule->fallback);
    return RECORD_DEFAULT;
}

static bool accepts(const RecordRule *rule, const void *data, uint16_t size)
{
    if (rule->save == SAVE_REFUSED || !data)
        return false;
    if (rule->save == SAVE_NONEMPTY && !size)
        return false;
    return !rule->size || size == rule->size;
}

RecordStatus save_record(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return RECORD_UNKNOWN;
    const RecordRule *rule = rule_for(index);
    if (!accepts(rule, data, size))
        return rule->refused;
    return write_named(key->name, data, size) ? RECORD_OK : rule->failed;
}
