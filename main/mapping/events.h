#ifndef MAIN_MAPPING_EVENTS_H
#define MAIN_MAPPING_EVENTS_H

#include "mapping/state.h"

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
int add_event(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source);
int append_event(ActionQueue *queue, const ActionEvent *event);
void clear_events(ActionQueue *queue);
int schedule_action(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source, uint16_t delay);
void clear_layer_events(ActionQueue *queue);
void run_events(ActionQueue *queue, MappingRuntime *rt, MappingResult *out, uint32_t elapsed);

#endif
