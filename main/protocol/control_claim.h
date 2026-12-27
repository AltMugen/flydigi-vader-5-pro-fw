#ifndef MAIN_CONTROL_CLAIM_H
#define MAIN_CONTROL_CLAIM_H

#include <stdbool.h>
#include <stdint.h>

/* A program on the host other than the vendor's can claim the outputs under a
 * name; while it holds them, the controller sends DirectInput reports on every
 * tick and no XInput reports. set_control() in handlers.h claims and releases
 * them. */
bool third_party_active(void);
/* A valid SET_CONTROL payload that renews its existing owner, not a new claim. */
bool control_is_renewal(const uint8_t *data, uint8_t size);
bool dinput_due(void);
void revoke_control(void);
void control_tick(void);
bool control_notice(uint8_t *reply);

#endif
