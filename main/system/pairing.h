#ifndef MAIN_PAIRING_H
#define MAIN_PAIRING_H

#include "system/modes.h"
#include <stdint.h>

/* What GlobalConfig.pairing holds for each mode that pairs. */
typedef enum { PAIRED = 1, PAIR_REQUESTED = 2 } PairingState;

void init_pairing(void);
/* PAIRED for a mode that does not pair. */
PairingState mode_pairing(ConnectionMode mode);
void mark_paired(void);
void reset_mode_pairing(ConnectionMode mode);
void reset_current_pairing(void);
void apply_pairing(uint8_t transport, uint8_t state);

#endif
