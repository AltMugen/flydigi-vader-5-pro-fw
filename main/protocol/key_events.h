#ifndef MAIN_KEY_EVENTS_H
#define MAIN_KEY_EVENTS_H

#include "input/inputs.h"

void key_events_init(void);
void register_key_events(void);
void report_key_events(const Inputs *inputs);

#endif
