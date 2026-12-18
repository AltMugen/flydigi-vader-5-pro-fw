#ifndef MAIN_PAIRING_H
#define MAIN_PAIRING_H

#include <stdint.h>

enum { PAIRED = 1, PAIR_REQUESTED = 2 };

void init_pairing(void);
void pairing_start(void);
void pairing_tick(void);
uint8_t mode_pairing(uint8_t mode);
void mark_paired(void);
void reset_mode_pairing(uint8_t mode);
void reset_current_pairing(void);
void apply_pairing(uint8_t transport, uint8_t state);
uint32_t battery_status(void);

#endif
