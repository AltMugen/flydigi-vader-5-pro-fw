#ifndef SI_RUMBLE_H
#define SI_RUMBLE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    uint8_t raw, amplitude, min, max, hold_ticks, timeout_ticks, auxiliary;
    bool previously_active;
} SiRumbleChannel;
typedef struct {
    SiRumbleChannel side[2]; /* original offsets 28/29, 30/31, 32/33 etc. */
    uint8_t profile;
    bool override_active;
    uint8_t outgoing[2];
    uint8_t switch_decoder_a_history, switch_decoder_b_history, switch_left_active;
} SiRumbleState;
uint8_t si_rumble_map(SiRumbleState *state, unsigned side, uint8_t request);
void si_rumble_update(SiRumbleState *state, uint8_t left, uint8_t right);
void si_rumble_override(SiRumbleState *state, uint8_t amplitude);
void si_rumble_pulse_tick(SiRumbleState *state);
void si_rumble_service_tick(SiRumbleState *state);
void si_rumble_timeout_tick(SiRumbleState *state);
void si_rumble_publish(SiRumbleState *state, uint8_t controller_mode);
void si_rumble_hid_percent(SiRumbleState *state, uint8_t left, uint8_t right);
bool si_switch_rumble_decode_a(uint8_t *history, uint8_t data[4]);
bool si_switch_rumble_decode_b(uint8_t *history, uint8_t data[4]);
typedef bool (*SiSwitchDecode)(uint8_t *history, uint8_t data[4]);
void si_switch_rumble_apply(SiRumbleState *s, uint8_t data[8], bool variant_a,
                            SiSwitchDecode decode_a);
#endif
