#ifndef MAIN_MAPPING_EVENT_QUEUE_H
#define MAIN_MAPPING_EVENT_QUEUE_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

enum {
    EVENT_PRESS = 1,
    EVENT_RELEASE = 2,
    EVENT_END_ACTION = 3,
    EVENT_START_MACRO = 10,
    EVENT_STOP_MACRO = 11,
    EVENT_SHIFT = 20,
    EVENT_LAYER = 21
};

void compact_events(ActionQueue *queue);
void events_init(ActionQueue *queue);
bool add_event(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source);
bool append_event(ActionQueue *queue, const ActionEvent *event);
void clear_events(ActionQueue *queue);
bool schedule_action(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source,
                     uint16_t delay);
void clear_layer_events(ActionQueue *queue);
void run_events(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                FrameResult *out, uint32_t elapsed);

#endif
