#ifndef MAIN_STICK_FILTERS_H
#define MAIN_STICK_FILTERS_H

#include <stdbool.h>
#include <stdint.h>

void load_stick_filters(void);
bool set_stick_filter(uint8_t filter, bool enabled);
void save_stick_filters(void);
void reset_stick_filters(void);

#endif
