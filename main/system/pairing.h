#ifndef MAIN_PAIRING_H
#define MAIN_PAIRING_H

#include <stdint.h>

/* What GlobalConfig.pairing holds for each mode that pairs. */
typedef enum { PAIRED = 1, PAIR_REQUESTED = 2 } PairingState;

void init_pairing(void);
/* The PairingState of a ConnectionMode; PAIRED for a mode that does not pair. */
uint8_t mode_pairing(uint8_t mode);
void mark_paired(void);
void reset_mode_pairing(uint8_t mode);
void reset_current_pairing(void);
void apply_pairing(uint8_t transport, uint8_t state);

#endif
