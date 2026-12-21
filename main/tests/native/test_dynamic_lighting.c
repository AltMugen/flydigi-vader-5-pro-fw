/* Host test of the opt-in Main/display lighting adapter with mocked display
 * transport and device status. It uses the real prototype calculation and
 * scheduler through the same interface a future host command would drive. */
#include "../../../prototype/lighting/lighting.h"
#include "display/board_output.h"
#include "base/crc.h"
#include "lighting/animation.h"
#include "storage/records.h"
#include "system/dynamic_lighting.h"
#include "system/status.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static DeviceStatus device;
static OutputMode output = OUTPUT_WIRED;
static bool upload_pending;
static bool profile_active = true;
static uint8_t sent[128][LIGHTING_LED_COUNT * 3];
static unsigned sends;

static bool storage_present;
static bool active_present;
static bool storage_ready_mock = true;
static bool storage_fail_write;
static bool storage_corrupt_readback;
static bool reactions_present;
static uint8_t storage_blob[160];
static uint16_t storage_size;
static uint8_t reactions_blob[160];
static uint16_t reactions_size;
static uint8_t active_value;
static unsigned storage_writes;
static unsigned reactions_writes;
static unsigned active_writes;

bool storage_ready(void)
{
    return storage_ready_mock;
}

StorageBlobResult read_named_blob(const char *name, void *out, uint16_t size)
{
    assert(name && out);
    if (!storage_ready_mock)
        return STORAGE_BLOB_ERROR;
    if (strcmp(name, "f5.dyn_lit") == 0) {
        if (!storage_present)
            return STORAGE_BLOB_EMPTY;
        if (size != storage_size)
            return STORAGE_BLOB_ERROR;
        memcpy(out, storage_blob, size);
        return STORAGE_BLOB_OK;
    }
    if (strcmp(name, "f5.dyn_rx") == 0) {
        if (!reactions_present)
            return STORAGE_BLOB_EMPTY;
        if (size != reactions_size)
            return STORAGE_BLOB_ERROR;
        memcpy(out, reactions_blob, size);
        return STORAGE_BLOB_OK;
    }
    if (strcmp(name, "f5.dyn_anim") == 0)
        return STORAGE_BLOB_EMPTY;
    assert(strcmp(name, "f5.dyn_on") == 0 && size == 1);
    if (!active_present)
        return STORAGE_BLOB_EMPTY;
    memcpy(out, &active_value, 1);
    return STORAGE_BLOB_OK;
}

bool write_named(const char *name, const void *data, uint16_t size)
{
    assert(name && data);
    if (!storage_ready_mock || storage_fail_write)
        return false;
    if (strcmp(name, "f5.dyn_lit") == 0) {
        assert(size <= sizeof storage_blob);
        ++storage_writes;
        memcpy(storage_blob, data, size);
        storage_size = size;
        storage_present = true;
        if (storage_corrupt_readback)
            storage_blob[size / 2] ^= 0x40;
        return true;
    }
    if (strcmp(name, "f5.dyn_rx") == 0) {
        assert(size <= sizeof reactions_blob);
        ++reactions_writes;
        memcpy(reactions_blob, data, size);
        reactions_size = size;
        reactions_present = true;
        if (storage_corrupt_readback)
            reactions_blob[size / 2] ^= 0x40;
        return true;
    }
    assert(strcmp(name, "f5.dyn_on") == 0 && size == 1);
    ++active_writes;
    memcpy(&active_value, data, 1);
    active_present = true;
    if (storage_corrupt_readback)
        active_value ^= 0x80;
    return true;
}

const DeviceStatus *device_status(void)
{
    return &device;
}

OutputMode board_output_mode(void)
{
    return output;
}

bool display_upload_pending(void)
{
    return upload_pending;
}

bool indication_profile_lighting_active(void)
{
    return profile_active;
}

static bool playback_expected;

bool send_colors(const void *data, uint16_t length)
{
    assert(!playback_expected && length == 30 && sends < 128);
    memcpy(sent[sends++], data, length);
    upload_pending = true;
    return true;
}

bool send_animation(const void *data, uint16_t length)
{
    assert(playback_expected && data && length == sizeof(Animation) && sends < 128);
    Animation animation;
    memcpy(&animation, data, sizeof animation);
    assert(animation.format == 3 && animation.last_frame == FRAME_COUNT - 1);
    assert(animation.interval == 10 && animation.brightness == 100);
    assert(animation.led_count == LED_COUNT && animation.gradient == 0);
    for (unsigned slot = 0; slot < FRAME_COUNT; ++slot) {
        for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
            assert(animation.frames[slot][i].red == animation.frames[0][i].red);
            assert(animation.frames[slot][i].green == animation.frames[0][i].green);
            assert(animation.frames[slot][i].blue == animation.frames[0][i].blue);
        }
    }
    for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
        sent[sends][3 * i + 0] = animation.frames[0][i].red;
        sent[sends][3 * i + 1] = animation.frames[0][i].green;
        sent[sends][3 * i + 2] = animation.frames[0][i].blue;
    }
    ++sends;
    upload_pending = true;
    return true;
}

static void frame_into(const LightingFrame *frame, uint8_t out[30])
{
    for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
        out[3 * i + 0] = frame->leds[i].green;
        out[3 * i + 1] = frame->leds[i].red;
        out[3 * i + 2] = frame->leds[i].blue;
    }
}

int main(void)
{
    LightingConfig config;
    lighting_config_default(&config);
    memset(&device, 0, sizeof device);
    dynamic_lighting_init();
    assert(!dynamic_lighting_enabled());
    assert(!dynamic_lighting_dirty());
    uint8_t exported[160];
    size_t exported_size = 0;
    assert(dynamic_lighting_export(exported, sizeof exported, &exported_size));
    assert(exported_size == dynamic_lighting_encoded_size());
    assert(exported_size == lighting_config_encoded_size());
    assert(!dynamic_lighting_export(exported, exported_size - 1, &exported_size));
    dynamic_lighting_enable(false);

    Inputs inputs;
    memset(&inputs, 0, sizeof inputs);
    inputs.controls.imu_valid = 1;
    inputs.controls.accel[0] = 2048;
    inputs.battery.valid = 1;
    inputs.battery.mv = 3600;
    device.charging = true;

    /* Before the opt-in is enabled the standard records stay untouched. */
    dynamic_lighting_update(&inputs, 1000);
    assert(sends == 0);

    uint8_t blob[160];
    size_t size = 0;
    config.refresh_ms = 50;
    config.width_q8 = 128;
    config.tail_q8 = 0;
    config.charge.mode = LIGHTING_CHARGE_OFF;
    config.smoothing_ms = 0;
    assert(lighting_config_encode(&config, blob, sizeof blob, &size) == LIGHTING_OK);
    assert(dynamic_lighting_configure(blob, size));
    dynamic_lighting_enable(true);

    /* First frame queues immediately and matches the pure calculation. */
    dynamic_lighting_update(&inputs, 0);
    assert(sends == 1);
    LightingState state;
    LightingInput input = {
        .imu_valid = true, .charging = true, .battery_valid = true, .battery_mv = 3600};
    input.accel[0] = 2048;
    LightingFrame expected;
    lighting_init(&state);
    assert(lighting_update(&state, &config, &input, 0, &expected) == LIGHTING_OK);
    uint8_t bytes[30];
    frame_into(&expected, bytes);
    assert(memcmp(sent[0], bytes, sizeof bytes) == 0);

    /* No new upload while one is pending, even if the frame changed. */
    upload_pending = false; /* display_poll consumed the upload and exchanged input */
    input.accel[0] = 4096;
    inputs.controls.accel[0] = 4096;
    dynamic_lighting_update(&inputs, 10);
    assert(sends == 1); /* 16 ms stream period */
    upload_pending = true;
    dynamic_lighting_update(&inputs, 100);
    assert(sends == 1);
    upload_pending = false;
    dynamic_lighting_update(&inputs, 0);
    assert(sends == 2); /* capped elapsed allowed this one */

    /* Unchanged frame waits for cooldown and never resends; change after
     * cooldown does, with the same priority gate. */
    upload_pending = false;
    for (unsigned i = 0; i < 5; ++i) {
        dynamic_lighting_update(&inputs, 80);
        upload_pending = false;
    }
    unsigned before = sends;
    dynamic_lighting_update(&inputs, 100);
    upload_pending = false;
    assert(sends == before);
    inputs.controls.accel[0] = -4096;
    profile_active = false;
    dynamic_lighting_update(&inputs, 100);
    assert(sends == before);
    profile_active = true;
    dynamic_lighting_update(&inputs, 80);
    assert(sends == before + 1);

    /* Display off/shutdown is not a valid upload target. */
    before = sends;
    output = OUTPUT_SHUTDOWN;
    upload_pending = false;
    inputs.controls.accel[0] = 0;
    dynamic_lighting_update(&inputs, 100);
    assert(sends == before);
    output = OUTPUT_WIRED;
    dynamic_lighting_update(&inputs, 80);
    assert(sends == before + 1);
    before = sends;

    /* Invalid or truncated blobs are rejected without disturbing the active
     * configuration, and disabling returns control to standard effects. */
    blob[size - 1] ^= 0x80;
    assert(!dynamic_lighting_configure(blob, size));
    assert(!dynamic_lighting_configure(blob, size - 1));
    upload_pending = false;
    inputs.controls.accel[0] = 2048;
    dynamic_lighting_update(&inputs, 80);
    assert(sends == before + 1);
    upload_pending = false;
    dynamic_lighting_invalidate();
    dynamic_lighting_update(&inputs, 15);
    assert(sends == before + 1);
    dynamic_lighting_update(&inputs, 1);
    assert(sends == before + 2);
    ++before;
    dynamic_lighting_enable(false);
    upload_pending = false;
    inputs.controls.accel[0] = 4096;
    dynamic_lighting_update(&inputs, 1000);
    assert(sends == before + 1);

    /* Persistence uses only the standard named EasyFlash blob path, saves
     * pending changes on explicit request (never per frame) and verifies
     * readback. A fresh instance without saved data is disabled. */
    storage_present = false;
    reactions_present = false;
    active_present = false;
    storage_ready_mock = true;
    storage_fail_write = false;
    storage_corrupt_readback = false;
    storage_writes = 0;
    reactions_writes = 0;
    active_writes = 0;
    dynamic_lighting_init();
    assert(!dynamic_lighting_load());
    assert(!dynamic_lighting_enabled());
    assert(lighting_config_encode(&config, blob, sizeof blob, &size) == LIGHTING_OK);
    assert(dynamic_lighting_configure(blob, size));
    assert(dynamic_lighting_dirty());
    dynamic_lighting_enable(true);
    assert(dynamic_lighting_save());
    assert(!dynamic_lighting_dirty());
    assert(storage_writes == 1 && active_writes == 1 && storage_present && active_present);
    assert(storage_size == lighting_config_encoded_size() && active_value == 1);
    assert(dynamic_lighting_save());
    assert(storage_writes == 1 && active_writes == 1);

    /* A fresh instance restores the saved custom config (charge off) and its
     * active marker, not the default charging overlay. */
    dynamic_lighting_init();
    assert(!dynamic_lighting_enabled());
    assert(dynamic_lighting_load());
    assert(dynamic_lighting_enabled());
    assert(!dynamic_lighting_dirty());
    upload_pending = false;
    profile_active = true;
    output = OUTPUT_WIRED;
    inputs.controls.accel[0] = 2048;
    device.charging = true;
    unsigned loaded_before = sends;
    dynamic_lighting_update(&inputs, 0);
    assert(sends == loaded_before + 1);
    assert(memcmp(sent[sends - 1], bytes, sizeof bytes) == 0);

    /* A corrupt stored blob is rejected without touching the active config. */
    storage_blob[20] ^= 0x80;
    assert(!dynamic_lighting_load());
    upload_pending = false;
    inputs.controls.accel[0] = -4096;
    dynamic_lighting_update(&inputs, 80);
    assert(sends == loaded_before + 2);
    lighting_init(&state);
    LightingInput changed = input;
    changed.accel[0] = -4096;
    assert(lighting_update(&state, &config, &changed, 0, &expected) == LIGHTING_OK);
    frame_into(&expected, bytes);
    assert(memcmp(sent[sends - 1], bytes, sizeof bytes) == 0);
    storage_blob[20] ^= 0x80;

    /* A saved active marker alone never enables the default config. */
    active_value = 1;
    storage_present = false;
    dynamic_lighting_init();
    assert(!dynamic_lighting_load());
    assert(!dynamic_lighting_enabled());
    storage_present = true;

    /* Disabling for a standard lighting write marks only the active marker
     * dirty; the saved config itself is not rewritten. */
    dynamic_lighting_init();
    assert(dynamic_lighting_load());
    assert(dynamic_lighting_enabled());
    /* Re-applying the same canonical config is not a config change. */
    assert(dynamic_lighting_configure(blob, size));
    assert(!dynamic_lighting_dirty());
    storage_writes = 0;
    active_writes = 0;
    dynamic_lighting_enable(false);
    assert(dynamic_lighting_dirty());
    assert(dynamic_lighting_save());
    assert(storage_writes == 0 && active_writes == 1 && active_value == 0);
    dynamic_lighting_init();
    assert(dynamic_lighting_load());
    assert(!dynamic_lighting_enabled());

    /* Storage failures and failed readback are reported, not hidden. */
    assert(dynamic_lighting_configure(blob, size));
    dynamic_lighting_enable(true);
    storage_ready_mock = false;
    assert(!dynamic_lighting_save());
    assert(!dynamic_lighting_load());
    storage_ready_mock = true;
    storage_fail_write = true;
    assert(!dynamic_lighting_save());
    assert(dynamic_lighting_dirty());
    storage_fail_write = false;
    storage_corrupt_readback = true;
    assert(!dynamic_lighting_save());
    assert(dynamic_lighting_dirty());
    storage_corrupt_readback = false;
    assert(dynamic_lighting_save());
    assert(!dynamic_lighting_dirty());

    /* Button reactions travel as their own canonical LTRX blob. */
    LightingReactions reactions;
    lighting_reactions_default(&reactions);
    reactions.slots[0] = (LightingReaction){
        .kind = LIGHTING_REACTION_WAVE_CENTER,
        .button_mask = 1u << 3,
        .color = {10, 20, 30},
        .brightness = 75,
        .duration_ms = 400,
    };
    uint8_t reactions_bytes[160];
    size_t reactions_length = 0;
    assert(dynamic_lighting_reactions_encoded_size() == lighting_reactions_encoded_size());
    assert(lighting_reactions_encode(&reactions, reactions_bytes, sizeof reactions_bytes,
                                     &reactions_length) == LIGHTING_OK);
    assert(dynamic_lighting_configure_reactions(reactions_bytes, reactions_length));
    assert(dynamic_lighting_dirty());
    unsigned before_reactions_writes = reactions_writes;
    assert(dynamic_lighting_save());
    assert(reactions_writes == before_reactions_writes + 1 && reactions_present);
    assert(reactions_size == reactions_length);
    uint8_t exported_reactions[160];
    size_t exported_length = 0;
    assert(dynamic_lighting_export_reactions(exported_reactions, sizeof exported_reactions,
                                             &exported_length));
    assert(exported_length == reactions_length);
    assert(memcmp(exported_reactions, reactions_bytes, reactions_length) == 0);
    dynamic_lighting_init();
    assert(dynamic_lighting_load());
    assert(dynamic_lighting_export_reactions(exported_reactions, sizeof exported_reactions,
                                             &exported_length));
    assert(exported_length == reactions_length);
    assert(memcmp(exported_reactions, reactions_bytes, reactions_length) == 0);
    /* First save on an empty device, with only LTRX changed. */
    storage_present = reactions_present = active_present = false;
    dynamic_lighting_init();
    assert(dynamic_lighting_configure_reactions(reactions_bytes, reactions_length));
    dynamic_lighting_enable(true);
    assert(dynamic_lighting_save());
    assert(storage_present && reactions_present && active_value == 1);
    dynamic_lighting_init();
    assert(dynamic_lighting_load() && dynamic_lighting_enabled());
    assert(dynamic_lighting_export_reactions(exported_reactions, sizeof exported_reactions,
                                             &exported_length));
    assert(memcmp(exported_reactions, reactions_bytes, reactions_length) == 0);

    /* A fast requested cadence must not monopolize the shared board bus. */
    config.refresh_ms = 1;
    assert(lighting_config_encode(&config, blob, sizeof blob, &size) == LIGHTING_OK);
    assert(dynamic_lighting_configure(blob, size));
    sends = 0;
    upload_pending = false;
    inputs.controls.accel[0] = 4096;
    dynamic_lighting_update(&inputs, 0);
    assert(dynamic_lighting_streaming());
    for (unsigned ms = 1; ms <= 800; ++ms) {
        upload_pending = false;
        inputs.controls.accel[0] = (ms / 16) % 2 ? -4096 : 4096;
        dynamic_lighting_update(&inputs, 1);
        assert(sends == 1 + ms / 16);
    }

    /* Real ABXY mask and 1 ms tap, with the original 500 ms blue wave. */
    reactions.slots[0] = (LightingReaction){
        .kind = LIGHTING_REACTION_WAVE_CENTER,
        .button_mask = 432,
        .color = {0, 0, 255},
        .brightness = 20,
        .duration_ms = 500,
    };
    assert(lighting_reactions_encode(&reactions, reactions_bytes, sizeof reactions_bytes,
                                     &reactions_length) == LIGHTING_OK);
    assert(dynamic_lighting_configure_reactions(reactions_bytes, reactions_length));
    uint8_t base[30];
    memcpy(base, sent[sends - 1], 30);
    unsigned center = 0, edge = 0;
    for (unsigned ms = 1; ms <= 544; ++ms) {
        upload_pending = false;
        inputs.controls.buttons.a = ms == 1;
        dynamic_lighting_update(&inputs, 1);
        if (!center && sent[sends - 1][14] > base[14])
            center = ms;
        /* The dot already saturates the blue channel on the left. */
        assert(sent[sends - 1][2] == 255);
        if (!edge && sent[sends - 1][29] > base[29])
            edge = ms;
    }
    assert(center && edge > center && !memcmp(base, sent[sends - 1], 30));
    /* Autonomous playback queues exactly once, including after display recovery. */
    uint8_t lant[ANIMATION_RECORD_SIZE];
    assert(dynamic_animation_export(lant, sizeof lant) == sizeof lant);
    lant[9 + 4] = FRAME_COUNT - 1;
    uint16_t crc = crc16(lant + 9, sizeof(Animation));
    lant[7] = crc & 255;
    lant[8] = crc >> 8;
    playback_expected = true;
    assert(dynamic_animation_configure(lant, sizeof lant));
    upload_pending = false;
    before = sends;
    dynamic_lighting_update(&inputs, 1);
    assert(sends == before + 1);
    upload_pending = false;
    for (unsigned ms = 0; ms < 500; ++ms)
        dynamic_lighting_update(&inputs, 1);
    assert(sends == before + 1);
    dynamic_lighting_invalidate();
    dynamic_lighting_update(&inputs, 79);
    assert(sends == before + 1);
    dynamic_lighting_update(&inputs, 1);
    assert(sends == before + 2);
    puts("Dynamic lighting adapter gating, packing, priority, scheduler and storage passed");
    return 0;
}
