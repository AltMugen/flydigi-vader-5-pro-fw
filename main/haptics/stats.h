#ifndef MAIN_HAPTICS_STATS_H
#define MAIN_HAPTICS_STATS_H

#include <stdbool.h>
#include <stdint.h>

void record_haptics(uint8_t lt_mode, uint8_t rt_mode, uint8_t left_mode, uint8_t right_mode,
                    const uint8_t *lt, const uint8_t *rt, const uint8_t *left, const uint8_t *right,
                    uint8_t count);
void count_motor_packet(bool valid);
uint8_t haptics_report(uint8_t *out);

#endif
