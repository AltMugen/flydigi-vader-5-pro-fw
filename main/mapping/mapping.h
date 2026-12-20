#ifndef MAIN_MAPPING_H
#define MAIN_MAPPING_H

#include "mapping/engine.h"
#include "base/frame.h"
#include "base/side.h"
#include <stdbool.h>

typedef struct {
    uint8_t major, minor;
    const char *build;
} MappingInfo;

typedef struct {
    uint8_t left, right;
    uint8_t remote_left, remote_right;
    uint8_t remote;
} FeedbackSources;

typedef struct {
    uint8_t left, right, local_left, local_right, active;
} Feedback;

typedef struct {
    uint8_t action, slot;
    const uint8_t *record;
    uint16_t size;
} MappingRequest;

void mapping_init(void);
void mapping_update(uint16_t elapsed, Inputs *inputs);
void mapping_info(MappingInfo *info);
void mapping_reload(const MappingRequest *request);
void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size);
void mapping_drain(void);
/* Whether the curve of this stick in the loaded profile holds its output at
 * the end point. The stick is then corrected to a circle before the mapping
 * sees it. */
bool mapping_clamps_stick(Side side);
/* Runs one sample through the engine: the controls become controls->mapped and
 * controls->keyboard. Both are left alone when the engine refuses. */
MappingStatus mapping_apply(Controls *controls, uint16_t elapsed);

#endif
