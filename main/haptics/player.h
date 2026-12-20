#ifndef MAIN_HAPTICS_PLAYER_H
#define MAIN_HAPTICS_PLAYER_H

#include <stdint.h>

/* What a trigger plays in TRIGGER_PROGRAM, in the order a host sends it. */
typedef struct {
    uint8_t type, press, release, sustained, gap;
    uint8_t gain, start_gain, end_gain, effect, release_effect;
} TriggerProgram;

void effects_init(void);
int select_effect(uint8_t side, uint8_t type, uint8_t x, uint8_t y, uint8_t press);
void load_effect(uint8_t side, const TriggerProgram *program);
uint8_t trigger_engaged(uint8_t side, uint8_t value);
void reset_effect(uint8_t side);
uint8_t render_effect(uint8_t lt, uint8_t rt, uint8_t *lt_out, uint8_t *rt_out, uint8_t *left_out,
                      uint8_t *right_out);

#endif
