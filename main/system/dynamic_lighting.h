#ifndef MAIN_DYNAMIC_LIGHTING_H
#define MAIN_DYNAMIC_LIGHTING_H

#include "lighting/animation.h"
#include "lighting/dynamic.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Opt-in dynamic lighting adapter for the Main/display path. Compile with
 * DYNAMIC_LIGHTING=1 (which defines F5_DYNAMIC_LIGHTING). The standard
 * lighting records remain active until a host commits a dynamic config or a
 * saved active state is loaded at boot. */
#ifdef F5_DYNAMIC_LIGHTING
void dynamic_lighting_invalidate(void);
void dynamic_lighting_init(void);
enum {
    LIGHTING_TAG_SIZE = 4,
    ANIMATION_RECORD_VERSION = 1,
    LIGHT_STATUS_VERSION = 1,
    LIGHT_STATUS_SAVE_FAILED = 1,
    LIGHT_STATUS_EXTENDED_LAYERS = 2,
};
typedef struct __attribute__((packed)) {
    uint8_t tag[LIGHTING_TAG_SIZE], version;
    uint8_t size[2], checksum[2];
    Animation body;
} AnimationRecord;
typedef struct __attribute__((packed)) {
    uint8_t tag[LIGHTING_TAG_SIZE], version, owner, dirty, flags;
} LightStatusRecord;
enum {
    ANIMATION_RECORD_SIZE = sizeof(AnimationRecord),
    LIGHT_STATUS_SIZE = sizeof(LightStatusRecord)
};
bool dynamic_animation_configure(const uint8_t *data, size_t size);
uint16_t dynamic_animation_export(uint8_t *out, uint16_t capacity);
uint16_t dynamic_status_export(uint8_t *out, uint16_t capacity);
/* Decodes a versioned configuration blob from RAM and marks it dirty. It
 * never writes flash; the caller owns persistence when explicit saving is
 * wanted. Returns false and leaves the active config untouched when the blob
 * is invalid. */
bool dynamic_lighting_configure(const uint8_t *data, size_t size);
/* Encodes the active configuration as the canonical LTCF v2 blob into out.
 * Returns false when it does not fit; never changes state. */
bool dynamic_lighting_export(uint8_t *out, size_t capacity, size_t *length);
/* Size of the canonical LTCF v2 blob accepted by profile uploads. */
size_t dynamic_lighting_encoded_size(void);
/* Button-reaction configuration as the canonical LTRX v1 blob. */
bool dynamic_lighting_export_reactions(uint8_t *out, size_t capacity, size_t *length);
bool dynamic_lighting_configure_reactions(const uint8_t *data, size_t size);
size_t dynamic_lighting_reactions_encoded_size(void);
/* Restore the newest complete snapshot. If neither bank validates, keep
 * the initialized stock state. A read never writes flash. */
bool dynamic_lighting_load(void);
bool dynamic_lighting_dirty(void);
/* Write the inactive bank and verify it before clearing dirty flags. */
bool dynamic_lighting_save(void);
void dynamic_lighting_enable(bool enabled);
bool dynamic_lighting_enabled(void);
bool dynamic_lighting_streaming(void);
/* Prepare one transfer using only sampled state, without touching display
 * or bus. The caller must report synchronous queue acceptance immediately,
 * before another update; a later transport failure invalidates the frame. */
typedef enum {
    LIGHT_TRANSFER_NONE,
    LIGHT_TRANSFER_RGB,
    LIGHT_TRANSFER_ANIMATION
} LightTransferKind;
typedef struct {
    LightingFrame frame;
    const Animation *animation;
} LightTransfer;
LightTransferKind dynamic_lighting_prepare(const LightingInput *input, uint32_t elapsed_ms,
                                           bool upload_pending, LightTransfer *transfer);
void dynamic_lighting_complete(LightTransferKind kind, const LightTransfer *transfer,
                               bool accepted);
#endif

#endif
