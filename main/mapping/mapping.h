#ifndef MAIN_MAPPING_H
#define MAIN_MAPPING_H

#include "input/inputs.h"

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
void mapping_info(MappingInfo *info);
void mapping_reload(const MappingRequest *request);
void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size);
void mapping_drain(void);
void select_feedback(const FeedbackSources *sources, Feedback *out);
int apply_mapping(Controls *controls, uint32_t elapsed);

#endif
