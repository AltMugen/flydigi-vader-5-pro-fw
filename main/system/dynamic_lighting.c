#include "system/dynamic_lighting.h"

#ifdef F5_DYNAMIC_LIGHTING
#include "base/crc.h"
#include "display/board_output.h"
#include "display/indication.h"
#include "display/link.h"
#include "lighting/animation.h"
#include "../../prototype/lighting/lighting.h"
#include "storage/records.h"
#include "system/status.h"
#include <string.h>

enum { CONFIG_BLOB_CAPACITY = 160, ACTIVE_BLOB_SIZE = 1 };
enum { STREAM_MS = 16, PLAYBACK_RETRY_MS = 80 };
_Static_assert(sizeof(LightingFrame) == 30, "SI expects ten packed RGB triples");

typedef struct {
    LightingFrame last;
    uint32_t elapsed, buttons, pressed;
    bool valid, dirty, sampled;
} Stream;

static const char config_key[] = "f5.dyn_lit";
static const char reactions_key[] = "f5.dyn_rx";
enum { STOCK, DYNAMIC, PLAYBACK, HEADER_SIZE = 9 };
_Static_assert(sizeof(Animation) + HEADER_SIZE == ANIMATION_RECORD_SIZE, "LANT layout");
static const char animation_key[] = "f5.dyn_anim";
static const char active_key[] = "f5.dyn_on";

static struct {
    LightingConfig config;
    LightingReactions reactions;
    LightingState state;
    Stream stream;
    bool config_stored;
    bool initialized;
    uint8_t owner;
    uint8_t animation[ANIMATION_RECORD_SIZE];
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

static bool valid_animation(const uint8_t *data, size_t size)
{
    if (!data || size != ANIMATION_RECORD_SIZE || memcmp(data, "LANT", 4) || data[4] != 1 ||
        (data[5] | (data[6] << 8)) != sizeof(Animation))
        return false;
    const uint8_t *body = data + HEADER_SIZE;
    return (data[7] | (data[8] << 8)) == crc16(body, sizeof(Animation)) && body[0] == 0 &&
           body[1] == 3 && body[2] == 0 && body[3] == 0 && body[4] < FRAME_COUNT && body[5] != 0 &&
           body[6] == 100 && body[7] == LED_COUNT && body[8] == 0 && body[9] == 0;
}

bool dynamic_animation_configure(const uint8_t *data, size_t size)
{
    ensure_init();
    if (!valid_animation(data, size))
        return false;
    if (memcmp(dynamic.animation, data, size) || dynamic.owner != PLAYBACK) {
        memcpy(dynamic.animation, data, size);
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
    uint8_t *raw = dynamic.animation;
    memcpy(raw, "LANT", 4);
    raw[4] = 1;
    raw[5] = sizeof(Animation) & 255;
    raw[6] = sizeof(Animation) >> 8;
    Animation blank = {.format = 3, .interval = 10, .brightness = 100, .led_count = LED_COUNT};
    memcpy(raw + HEADER_SIZE, &blank, sizeof blank);
    uint16_t checksum = crc16(raw + HEADER_SIZE, sizeof blank);
    raw[7] = checksum & 255;
    raw[8] = checksum >> 8;
}

uint16_t dynamic_animation_export(uint8_t *out, uint16_t capacity)
{
    ensure_init();
    if (!out || capacity < ANIMATION_RECORD_SIZE)
        return 0;
    if (!dynamic.animation[0])
        init_blank_animation();
    memcpy(out, dynamic.animation, ANIMATION_RECORD_SIZE);
    return ANIMATION_RECORD_SIZE;
}

uint16_t dynamic_status_export(uint8_t *out, uint16_t capacity)
{
    if (!out || capacity < LIGHT_STATUS_SIZE)
        return 0;
    memcpy(out, "LSTA", 4);
    out[4] = 1;
    out[5] = dynamic.owner;
    out[6] = dynamic_lighting_dirty();
    out[7] = 2u | dynamic.save_failed; /* bit 1: extended layers */
    return LIGHT_STATUS_SIZE;
}

bool dynamic_lighting_load(void)
{
    ensure_init();
    if (!storage_ready())
        return false;
    uint8_t blob[CONFIG_BLOB_CAPACITY];
    size_t size = lighting_config_encoded_size();
    if (size > sizeof blob)
        return false;
    if (read_named_blob(config_key, blob, (uint16_t)size) != STORAGE_BLOB_OK)
        return false;
    LightingConfig config;
    if (lighting_config_decode(blob, size, &config) != LIGHTING_OK)
        return false;
    apply_config(&config);
    dynamic.config_stored = true;
    size_t reactions_size = lighting_reactions_encoded_size();
    uint8_t reactions_blob[CONFIG_BLOB_CAPACITY];
    LightingReactions reactions;
    if (reactions_size <= sizeof reactions_blob &&
        read_named_blob(reactions_key, reactions_blob, (uint16_t)reactions_size) ==
            STORAGE_BLOB_OK &&
        lighting_reactions_decode(reactions_blob, reactions_size, &reactions) == LIGHTING_OK)
        dynamic.reactions = reactions;
    uint8_t active = 0;
    if (read_named_blob(active_key, &active, ACTIVE_BLOB_SIZE) != STORAGE_BLOB_OK)
        active = 0;
    uint8_t saved[ANIMATION_RECORD_SIZE];
    bool have_animation = read_named_blob(animation_key, saved, sizeof saved) == STORAGE_BLOB_OK &&
                          valid_animation(saved, sizeof saved);
    if (have_animation)
        memcpy(dynamic.animation, saved, sizeof saved);
    dynamic.owner = active == PLAYBACK && have_animation ? PLAYBACK
                    : active == DYNAMIC                  ? DYNAMIC
                                                         : STOCK;
    dynamic.playback_pending = dynamic.owner == PLAYBACK;
    dynamic.retry_ms = 0;
    dynamic.animation_dirty = false;
    dynamic.save_failed = false;
    dynamic.config_dirty = false;
    dynamic.reactions_dirty = false;
    dynamic.active_dirty = false;
    return true;
}

bool dynamic_lighting_dirty(void)
{
    return dynamic.config_dirty || dynamic.reactions_dirty || dynamic.active_dirty ||
           dynamic.animation_dirty;
}

static bool save_records(void)
{
    ensure_init();
    if (!storage_ready())
        return false;
    uint8_t blob[CONFIG_BLOB_CAPACITY];
    size_t size = 0;
    /* A first LTRX-only save also needs a bootable LTCF base. */
    if (dynamic.config_dirty || (dynamic.owner != STOCK && !dynamic.config_stored)) {
        if (lighting_config_encode(&dynamic.config, blob, sizeof blob, &size) != LIGHTING_OK ||
            size > sizeof blob)
            return false;
        if (!write_named(config_key, blob, (uint16_t)size))
            return false;
        uint8_t check[CONFIG_BLOB_CAPACITY];
        if (read_named_blob(config_key, check, (uint16_t)size) != STORAGE_BLOB_OK ||
            memcmp(blob, check, size) != 0)
            return false;
        dynamic.config_stored = true;
        dynamic.config_dirty = false;
    }
    if (dynamic.reactions_dirty) {
        if (lighting_reactions_encode(&dynamic.reactions, blob, sizeof blob, &size) !=
                LIGHTING_OK ||
            size > sizeof blob)
            return false;
        if (!write_named(reactions_key, blob, (uint16_t)size))
            return false;
        uint8_t check[CONFIG_BLOB_CAPACITY];
        if (read_named_blob(reactions_key, check, (uint16_t)size) != STORAGE_BLOB_OK ||
            memcmp(blob, check, size) != 0)
            return false;
        dynamic.reactions_dirty = false;
    }
    if (dynamic.animation_dirty) {
        uint8_t check[ANIMATION_RECORD_SIZE];
        if (!write_named(animation_key, dynamic.animation, sizeof check) ||
            read_named_blob(animation_key, check, sizeof check) != STORAGE_BLOB_OK ||
            memcmp(check, dynamic.animation, sizeof check))
            return false;
        dynamic.animation_dirty = false;
    }
    if (dynamic.active_dirty) {
        uint8_t active = dynamic.owner;
        uint8_t check = 0;
        if (!write_named(active_key, &active, ACTIVE_BLOB_SIZE) ||
            read_named_blob(active_key, &check, ACTIVE_BLOB_SIZE) != STORAGE_BLOB_OK ||
            check != active)
            return false;
        dynamic.active_dirty = false;
    }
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
    uint8_t owner = enabled ? DYNAMIC : STOCK;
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

void dynamic_lighting_charge_event(void)
{
    ensure_init();
    lighting_charge_event(&dynamic.state, &dynamic.config);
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
static void stream_rgb(const Inputs *inputs, uint32_t elapsed)
{
    Stream *s = &dynamic.stream;
    uint32_t buttons = inputs->controls.buttons.mask;
    if (s->sampled)
        s->pressed |= buttons & ~s->buttons;
    s->buttons = buttons;
    s->sampled = true;
    s->elapsed = elapsed > UINT32_MAX - s->elapsed ? UINT32_MAX : s->elapsed + elapsed;
    /* Legacy presets used 40-50 ms to protect full animation uploads.
     * Preserve deliberate slow steps, but never slow down a button wave. */
    uint32_t period = dynamic.config.refresh_ms;
    if (period <= 50 || s->pressed)
        period = STREAM_MS;
    for (unsigned i = 0; i < LIGHTING_REACTION_SLOTS; ++i)
        if (dynamic.state.reaction_active[i])
            period = STREAM_MS;
    if ((s->valid && s->elapsed < period) || display_upload_pending())
        return;

    LightingInput input = {
        .imu_valid = inputs->controls.imu_valid != 0,
        .charging = device_status()->charging,
        .battery_mv = inputs->battery.mv,
        .battery_valid = inputs->battery.valid != 0,
        .buttons = buttons | s->pressed,
        .lt = inputs->controls.lt,
        .rt = inputs->controls.rt,
    };
    for (unsigned i = 0; i < 3; ++i)
        input.accel[i] = inputs->controls.accel[i];
    /* A second press may follow a release entirely between two frames. */
    dynamic.state.previous_buttons &= ~s->pressed;
    LightingFrame frame;
    uint32_t dt = s->elapsed;
    s->elapsed = 0;
    s->pressed = 0;
    if (lighting_update_with_reactions(&dynamic.state, &dynamic.config, &dynamic.reactions, &input,
                                       dt, &frame) != LIGHTING_OK)
        return;
    if (s->valid && !s->dirty && !memcmp(&frame, &s->last, sizeof frame))
        return;
    /* SI command 0x33 consumes GRB. The 0x31 animation path uses RGB. */
    uint8_t grb[sizeof frame];
    for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
        grb[3 * i] = frame.leds[i].green;
        grb[3 * i + 1] = frame.leds[i].red;
        grb[3 * i + 2] = frame.leds[i].blue;
    }
    if (send_colors(grb, sizeof grb)) {
        s->valid = true;
        s->dirty = false;
        s->last = frame;
    }
}

void dynamic_lighting_update(const Inputs *inputs, uint32_t elapsed_ms)
{
    if (dynamic.owner == STOCK || !inputs)
        return;
    OutputMode output = board_output_mode();
    if (!indication_profile_lighting_active() || output == OUTPUT_OFF ||
        output == OUTPUT_SHUTDOWN) {
        dynamic_lighting_invalidate();
        return;
    }

    if (dynamic.owner == PLAYBACK) {
        /* SI loops the whole animation. Requeue only after a failed transfer,
         * a priority override, or an explicit change of animation. */
        if (!dynamic.playback_pending)
            return;
        dynamic.retry_ms = elapsed_ms >= dynamic.retry_ms ? 0 : dynamic.retry_ms - elapsed_ms;
        if (!dynamic.retry_ms && !display_upload_pending() &&
            send_animation(dynamic.animation + HEADER_SIZE, sizeof(Animation))) {
            dynamic.playback_pending = false;
            dynamic.retry_ms = PLAYBACK_RETRY_MS;
        }
        return;
    }

    stream_rgb(inputs, elapsed_ms);
}

#else
typedef int dynamic_lighting_disabled_translation_unit;
#endif
