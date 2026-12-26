#ifndef MAIN_MAPPING_H
#define MAIN_MAPPING_H

#include "mapping/engine.h"
#include "base/frame.h"
#include "base/haptic_source.h"
#include "base/side.h"
#include <stdbool.h>

typedef struct {
    uint8_t major, minor;
    const char *build;
} MappingInfo;

void mapping_init(void);

/* Asks for this record to be loaded before the next sample. The record is not
 * copied, so it has to stay in place until then. When too many wait already,
 * the request is dropped. */
void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size);

/* Loads what was asked for since the last call, the newest last. */
void mapping_drain(void);

/* One sample: loads the records that wait, chooses the rumble the curves see
 * and maps the controls. The rumble comes from companion when that says its
 * levels count, and from feedback otherwise; feedback->active is written.
 * Does nothing more than load until a first record has been accepted. */
void mapping_update(uint16_t elapsed, const CompanionInput *companion, Feedback *feedback,
                    Controls *controls, HapticSourcePolicy policy);

void mapping_info(MappingInfo *info);

/* Whether the curve of this stick in the loaded profile holds its output at
 * the end point. The stick is then corrected to a circle before the mapping
 * sees it. */
bool mapping_clamps_stick(Side side);

/* Runs one sample through the engine: the controls become controls->mapped and
 * controls->keyboard. Both are left alone when the engine refuses. */
MappingStatus mapping_apply(Controls *controls, uint16_t elapsed);

#endif
