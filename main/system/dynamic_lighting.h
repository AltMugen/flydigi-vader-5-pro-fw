#ifndef MAIN_DYNAMIC_LIGHTING_H
#define MAIN_DYNAMIC_LIGHTING_H

#include "base/frame.h"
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
enum { ANIMATION_RECORD_SIZE = 329, LIGHT_STATUS_SIZE = 8 };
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
/* Loads the last saved versioned blob from the existing EasyFlash named key
 * (f5.dyn_lit) and the saved active marker (f5.dyn_on). Missing, unreadable
 * or invalid data keeps the current config and returns false. A saved active
 * marker enables the effect only together with a valid config. Never called
 * per frame. */
bool dynamic_lighting_load(void);
/* True when the config or the active marker still needs a verified save. */
bool dynamic_lighting_dirty(void);
/* Saves pending config and active-marker changes through the standard
 * EasyFlash write path and verifies readback. Each pending part is cleared
 * only after its readback matches; nothing is written when nothing is dirty.
 * Callers must not invoke it per frame. */
bool dynamic_lighting_save(void);
void dynamic_lighting_enable(bool enabled);
bool dynamic_lighting_enabled(void);
bool dynamic_lighting_streaming(void);
/* Starts a temporary charging indication when the configured mode asks for
 * an explicit event (future button-combination hook). */
void dynamic_lighting_charge_event(void);
/* Latch input edges every pass. Stream changed RGB triples at most once
 * per 16 ms. LANT is autonomous and only needs uploading on change. */
void dynamic_lighting_update(const Inputs *inputs, uint32_t elapsed_ms);
#endif

#endif
