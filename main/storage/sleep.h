#ifndef MAIN_STORAGE_SLEEP_H
#define MAIN_STORAGE_SLEEP_H

#include <stdint.h>

uint8_t load_sleep_state(uint8_t *state);
uint8_t save_sleep_state(uint8_t state);
uint8_t consume_wake_flag(void);
void clear_sleep_state(void);

#endif
