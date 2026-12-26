#include "system/dynamic_lighting.h"

#ifdef F5_DYNAMIC_LIGHTING
#include "base/bytes.h"
#include "base/crc.h"
#include "storage/records.h"
#include <string.h>

enum { CONFIG_BLOB_CAPACITY = LIGHTING_CONFIG_SIZE };
enum { STREAM_MS = 16, PLAYBACK_RETRY_MS = 80 };
_Static_assert(sizeof(LightingFrame) == 30, "SI expects ten packed RGB triples");

typedef struct {
    LightingFrame last;
    uint32_t elapsed, buttons, pressed;
    bool valid, dirty, sampled, reacting, settled;
} Stream;

typedef enum { STOCK, DYNAMIC, PLAYBACK } LightingOwner;
enum {
    ANIMATION_FORMAT_RGB = 3,
    ANIMATION_FULL_BRIGHTNESS = 100,
    ANIMATION_DEFAULT_INTERVAL = 10,
    LIGHTING_BANK_COUNT = 2
};
_Static_assert(ANIMATION_RECORD_SIZE == 329, "LANT layout");
_Static_assert(LIGHT_STATUS_SIZE == 8, "LSTA layout");
static const uint8_t animation_tag[LIGHTING_TAG_SIZE] = {'L', 'A', 'N', 'T'};
static const uint8_t status_tag[LIGHTING_TAG_SIZE] = {'L', 'S', 'T', 'A'};

static struct {
    LightingConfig config;
    LightingReactions reactions;
    LightingState state;
    Stream stream;
    uint32_t generation;
    unsigned next_bank;
    bool initialized;
    LightingOwner owner;
    AnimationRecord animation;
    bool animation_dirty;
    bool playback_pending;
    bool save_failed;
    uint32_t retry_ms;
    bool config_dirty;
    bool reactions_dirty;
    bool active_dirty;
} dynamic;

static void ensure_init(void)
{
    if (dynamic.initialized)
        return;
    lighting_config_default(&dynamic.config);
    lighting_reactions_default(&dynamic.reactions);
    lighting_init(&dynamic.state);
    dynamic.initialized = true;
}

void dynamic_lighting_init(void)
{
    memset(&dynamic, 0, sizeof dynamic);
    ensure_init();
}

static void apply_config(const LightingConfig *config)
{
    dynamic.config = *config;
    lighting_init(&dynamic.state);
    dynamic.stream = (Stream){0};
}

bool dynamic_lighting_configure(const uint8_t *data, size_t size)
{
    ensure_init();
    LightingConfig config;
    if (lighting_config_decode(data, size, &config) != LIGHTING_OK)
        return false;
    uint8_t old_blob[CONFIG_BLOB_CAPACITY], new_blob[CONFIG_BLOB_CAPACITY];
    size_t old_size = 0, new_size = 0;
    bool changed =
        lighting_config_encode(&dynamic.config, old_blob, sizeof old_blob, &old_size) !=
            LIGHTING_OK ||
        lighting_config_encode(&config, new_blob, sizeof new_blob, &new_size) != LIGHTING_OK ||
        old_size != new_size || memcmp(old_blob, new_blob, old_size) != 0;
    apply_config(&config);
    if (changed)
        dynamic.config_dirty = true;
    return true;
}

bool dynamic_lighting_export(uint8_t *out, size_t capacity, size_t *length)
{
    ensure_init();
    if (!out || !length)
        return false;
    return lighting_config_encode(&dynamic.config, out, capacity, length) == LIGHTING_OK;
}

size_t dynamic_lighting_encoded_size(void)
{
    return lighting_config_encoded_size();
}

bool dynamic_lighting_export_reactions(uint8_t *out, size_t capacity, size_t *length)
{
    ensure_init();
    if (!out || !length)
        return false;
    return lighting_reactions_encode(&dynamic.reactions, out, capacity, length) == LIGHTING_OK;
}

bool dynamic_lighting_configure_reactions(const uint8_t *data, size_t size)
{
    ensure_init();
    LightingReactions reactions;
    if (lighting_reactions_decode(data, size, &reactions) != LIGHTING_OK)
        return false;
    uint8_t old_blob[CONFIG_BLOB_CAPACITY], new_blob[CONFIG_BLOB_CAPACITY];
    size_t old_size = 0, new_size = 0;
    bool changed = lighting_reactions_encode(&dynamic.reactions, old_blob, sizeof old_blob,
                                             &old_size) != LIGHTING_OK ||
                   lighting_reactions_encode(&reactions, new_blob, sizeof new_blob, &new_size) !=
                       LIGHTING_OK ||
                   old_size != new_size || memcmp(old_blob, new_blob, old_size) != 0;
    dynamic.reactions = reactions;
    dynamic.stream.settled = false;
    dynamic.stream.reacting = false;
    dynamic.stream.pressed = 0;
    for (unsigned i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        dynamic.state.reaction_active[i] = 0;
        dynamic.state.reaction_elapsed_ms[i] = 0;
    }
    if (changed)
        dynamic.reactions_dirty = true;
    return true;
}

size_t dynamic_lighting_reactions_encoded_size(void)
{
    return lighting_reactions_encoded_size();
}

static bool valid_animation(const AnimationRecord *record)
{
    const Animation *body = &record->body;
    return memcmp(record->tag, animation_tag, sizeof record->tag) == 0 &&
           record->version == ANIMATION_RECORD_VERSION && get_le16(record->size) == sizeof *body &&
           get_le16(record->checksum) == crc16((const uint8_t *)body, sizeof *body) &&
           body->reserved == 0 && body->format == ANIMATION_FORMAT_RGB && body->reserved2[0] == 0 &&
           body->reserved2[1] == 0 && body->last_frame < FRAME_COUNT && body->interval != 0 &&
           body->brightness == ANIMATION_FULL_BRIGHTNESS && body->led_count == LED_COUNT &&
           body->gradient == 0 && body->reserved9 == 0;
}

bool dynamic_animation_configure(const uint8_t *data, size_t size)
{
    ensure_init();
    if (!data || size != sizeof(AnimationRecord) || !valid_animation((const AnimationRecord *)data))
        return false;
    if (memcmp(&dynamic.animation, data, size) != 0 || dynamic.owner != PLAYBACK) {
        memcpy(&dynamic.animation, data, size);
        dynamic.animation_dirty = true;
    }
    if (dynamic.owner != PLAYBACK)
        dynamic.active_dirty = true;
    dynamic.owner = PLAYBACK;
    dynamic.playback_pending = true;
    dynamic.retry_ms = 0;
    return true;
}

static void init_blank_animation(void)
{
    /* A valid black frame allows read-only capability discovery before first use. */
    AnimationRecord *record = &dynamic.animation;
    memcpy(record->tag, animation_tag, sizeof record->tag);
    record->version = ANIMATION_RECORD_VERSION;
    put_le16(record->size, sizeof record->body);
    record->body = (Animation){.format = ANIMATION_FORMAT_RGB,
                               .interval = ANIMATION_DEFAULT_INTERVAL,
                               .brightness = ANIMATION_FULL_BRIGHTNESS,
                               .led_count = LED_COUNT};
    put_le16(record->checksum, crc16((const uint8_t *)&record->body, sizeof record->body));
}

uint16_t dynamic_animation_export(uint8_t *out, uint16_t capacity)
{
    ensure_init();
    if (!out || capacity < ANIMATION_RECORD_SIZE)
        return 0;
    if (!dynamic.animation.tag[0])
        init_blank_animation();
    memcpy(out, &dynamic.animation, ANIMATION_RECORD_SIZE);
    return ANIMATION_RECORD_SIZE;
}

uint16_t dynamic_status_export(uint8_t *out, uint16_t capacity)
{
    if (!out || capacity < LIGHT_STATUS_SIZE)
        return 0;
    LightStatusRecord *record = (LightStatusRecord *)out;
    memcpy(record->tag, status_tag, sizeof record->tag);
    record->version = LIGHT_STATUS_VERSION;
    record->owner = dynamic.owner;
    record->dirty = dynamic_lighting_dirty();
    record->flags =
        LIGHT_STATUS_EXTENDED_LAYERS | (dynamic.save_failed ? LIGHT_STATUS_SAVE_FAILED : 0);
    return LIGHT_STATUS_SIZE;
}

/* A bank is committed by its own checksum. No third active flag can tear.
 * Access is serialized by the main loop. Keep buffers off the 2 KiB stack. */
typedef struct __attribute__((packed)) {
    uint8_t tag[LIGHTING_TAG_SIZE], generation[4], owner;
    uint8_t config[LIGHTING_CONFIG_SIZE], reactions[LIGHTING_REACTIONS_SIZE];
    AnimationRecord animation;
    uint8_t checksum[4];
} LightingBank;
enum { LIGHTING_BANK_SIZE = 576 };
_Static_assert(sizeof(LightingBank) == LIGHTING_BANK_SIZE, "lighting storage v1");
_Static_assert(offsetof(LightingBank, config) == 9, "bank config offset");
_Static_assert(offsetof(LightingBank, checksum) == LIGHTING_BANK_SIZE - 4, "bank CRC offset");
static const uint8_t bank_tag[LIGHTING_TAG_SIZE] = {'R', 'G', 'B', '1'};
static const char *const bank_keys[LIGHTING_BANK_COUNT] = {"f5.rgb_a", "f5.rgb_b"};
static LightingBank banks[LIGHTING_BANK_COUNT];

static bool valid_bank(const LightingBank *b)
{
    return !memcmp(b->tag, bank_tag, sizeof b->tag) && b->owner <= PLAYBACK &&
           get_le32(b->checksum) == crc32((const uint8_t *)b, offsetof(LightingBank, checksum)) &&
           valid_animation(&b->animation);
}

static bool load_banks(void)
{
    bool valid[LIGHTING_BANK_COUNT];
    for (unsigned i = 0; i < LIGHTING_BANK_COUNT; ++i)
        valid[i] = read_named_blob(bank_keys[i], &banks[i], sizeof banks[i]) == STORAGE_BLOB_OK &&
                   valid_bank(&banks[i]);
    unsigned first =
        valid[1] &&
        (!valid[0] || (int32_t)(get_le32(banks[1].generation) - get_le32(banks[0].generation)) > 0);
    for (unsigned n = 0; n < LIGHTING_BANK_COUNT; ++n) {
        unsigned i = first ^ n;
        if (!valid[i])
            continue;
        const LightingBank *b = &banks[i];
        LightingConfig config;
        LightingReactions reactions;
        if (lighting_config_decode(b->config, sizeof b->config, &config) != LIGHTING_OK ||
            lighting_reactions_decode(b->reactions, sizeof b->reactions, &reactions) != LIGHTING_OK)
            continue;
        dynamic_lighting_init();
        apply_config(&config);
        dynamic.reactions = reactions;
        dynamic.animation = b->animation;
        dynamic.owner = b->owner;
        dynamic.playback_pending = b->owner == PLAYBACK;
        dynamic.next_bank = i ^ 1u;
        dynamic.generation = get_le32(b->generation);
        return true;
    }
    return false;
}

bool dynamic_lighting_load(void)
{
    ensure_init();
    if (!storage_ready())
        return false;
    return load_banks();
}

bool dynamic_lighting_dirty(void)
{
    return dynamic.config_dirty || dynamic.reactions_dirty || dynamic.active_dirty ||
           dynamic.animation_dirty;
}

static bool save_records(void)
{
    ensure_init();
    if (!dynamic_lighting_dirty())
        return true;
    if (!storage_ready())
        return false;
    unsigned index = dynamic.next_bank;
    LightingBank *b = &banks[index], *check = &banks[index ^ 1u];
    memcpy(b->tag, bank_tag, sizeof b->tag);
    put_le32(b->generation, dynamic.generation + 1);
    b->owner = dynamic.owner;
    size_t size;
    if (lighting_config_encode(&dynamic.config, b->config, sizeof b->config, &size) !=
            LIGHTING_OK ||
        size != sizeof b->config ||
        lighting_reactions_encode(&dynamic.reactions, b->reactions, sizeof b->reactions, &size) !=
            LIGHTING_OK ||
        size != sizeof b->reactions ||
        dynamic_animation_export((uint8_t *)&b->animation, sizeof b->animation) !=
            sizeof b->animation)
        return false;
    put_le32(b->checksum, crc32((const uint8_t *)b, offsetof(LightingBank, checksum)));
    if (!write_named(bank_keys[index], b, sizeof *b) ||
        read_named_blob(bank_keys[index], check, sizeof *check) != STORAGE_BLOB_OK ||
        memcmp(check, b, sizeof *b) != 0)
        return false;
    dynamic.next_bank ^= 1u;
    dynamic.generation = get_le32(b->generation);
    dynamic.config_dirty = dynamic.reactions_dirty = false;
    dynamic.active_dirty = dynamic.animation_dirty = false;
    return true;
}

bool dynamic_lighting_save(void)
{
    dynamic.save_failed = !save_records();
    return !dynamic.save_failed;
}

void dynamic_lighting_enable(bool enabled)
{
    ensure_init();
    LightingOwner owner = enabled ? DYNAMIC : STOCK;
    if (dynamic.owner != owner) {
        dynamic.stream = (Stream){0};
        if (enabled)
            lighting_init(&dynamic.state);
        dynamic.owner = owner;
        dynamic.active_dirty = true;
    }
}

bool dynamic_lighting_enabled(void)
{
    return dynamic.owner != STOCK;
}

/* The board may have lost the last frame. Preserve the rate limit even
 * after a transfer failure so a broken display cannot starve input. */
void dynamic_lighting_invalidate(void)
{
    dynamic.stream.dirty = true;
    if (dynamic.owner == PLAYBACK)
        dynamic.playback_pending = true;
}

bool dynamic_lighting_streaming(void)
{
    return dynamic.owner == DYNAMIC;
}

/* Sample every input pass. Keep even a tap that starts and ends while the
 * display bus is occupied. Render only the latest pose, never a backlog. */
static bool stream_rgb(const LightingInput *input, uint32_t elapsed, bool upload_pending,
                       LightingFrame *frame)
{
    Stream *s = &dynamic.stream;
    /* A static strip stays on SI until another owner, an edit or a retry.
     * Check priority above this point so overrides can invalidate the frame. */
    if (s->settled && !s->dirty)
        return false;
    uint32_t buttons = input->buttons;
    if (s->sampled)
        s->pressed |= buttons & ~s->buttons;
    s->buttons = buttons;
    s->sampled = true;
    s->elapsed = elapsed > UINT32_MAX - s->elapsed ? UINT32_MAX : s->elapsed + elapsed;
    /* Legacy presets used 40-50 ms to protect full animation uploads.
     * Preserve deliberate slow steps, but never slow down a button wave. */
    uint32_t period = dynamic.config.refresh_ms;
    if (period <= 50 || s->pressed || s->reacting)
        period = STREAM_MS;
    if ((s->valid && s->elapsed < period) || upload_pending)
        return false;

    LightingInput sample = *input;
    sample.buttons |= s->pressed;
    /* A second press may follow a release entirely between two frames. */
    dynamic.state.previous_buttons &= ~s->pressed;
    uint32_t dt = s->elapsed;
    s->elapsed = 0;
    s->pressed = 0;
    if (lighting_update_with_reactions(&dynamic.state, &dynamic.config, &dynamic.reactions, &sample,
                                       dt, frame) != LIGHTING_OK)
        return false;
    /* Only slow presets need a temporary higher cadence for active waves. */
    s->reacting = false;
    if (dynamic.config.refresh_ms > 50) {
        for (unsigned i = 0; i < LIGHTING_REACTION_SLOTS; ++i)
            s->reacting |= dynamic.state.reaction_active[i] != 0;
    }
    if (!dynamic.config.dot_brightness && dynamic.config.charge.mode == LIGHTING_CHARGE_OFF) {
        s->settled = true;
        for (unsigned i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
            if (dynamic.reactions.slots[i].kind != LIGHTING_REACTION_OFF) {
                s->settled = false;
                break;
            }
        }
    }
    if (s->valid && !s->dirty && !memcmp(frame, &s->last, sizeof *frame))
        return false;
    return true;
}

LightTransferKind dynamic_lighting_prepare(const LightingInput *input, uint32_t elapsed_ms,
                                           bool upload_pending, LightTransfer *transfer)
{
    if (dynamic.owner == STOCK)
        return LIGHT_TRANSFER_NONE;
    if (dynamic.owner == PLAYBACK) {
        if (!dynamic.playback_pending)
            return LIGHT_TRANSFER_NONE;
        dynamic.retry_ms = elapsed_ms >= dynamic.retry_ms ? 0 : dynamic.retry_ms - elapsed_ms;
        if (dynamic.retry_ms || upload_pending)
            return LIGHT_TRANSFER_NONE;
        transfer->animation = &dynamic.animation.body;
        return LIGHT_TRANSFER_ANIMATION;
    }
    return input && stream_rgb(input, elapsed_ms, upload_pending, &transfer->frame)
               ? LIGHT_TRANSFER_RGB
               : LIGHT_TRANSFER_NONE;
}

void dynamic_lighting_complete(LightTransferKind kind, const LightTransfer *transfer, bool accepted)
{
    if (kind == LIGHT_TRANSFER_ANIMATION && accepted) {
        dynamic.playback_pending = false;
        dynamic.retry_ms = PLAYBACK_RETRY_MS;
    } else if (kind == LIGHT_TRANSFER_RGB) {
        Stream *s = &dynamic.stream;
        if (accepted) {
            s->valid = true;
            s->dirty = false;
            s->last = transfer->frame;
        } else {
            s->settled = false;
        }
    }
}

#else
typedef int dynamic_lighting_disabled_translation_unit;
#endif
