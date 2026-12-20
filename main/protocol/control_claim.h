#ifndef MAIN_CONTROL_CLAIM_H
#define MAIN_CONTROL_CLAIM_H

#include <stdbool.h>
#include <stdint.h>

enum { CLAIM_NAME_LIMIT = 22 };

/* A program on the host other than the vendor's can claim the outputs under a
 * name; while it holds them, the controller sends DirectInput reports on every
 * tick and no XInput reports. This is what control_claim.c keeps about it. It
 * is declared here for the tests, which shorten the timeout; nothing else
 * reads it. */
typedef struct {
    /* A program holds the outputs. Set and cleared by set_control(), cleared
     * by revoke_control() and when timeout runs out. */
    bool claimed;
    /* The host asked for DirectInput reports without a claim. */
    bool dinput;
    /* The claim changed and the host has not been told; control_notice()
     * clears it. */
    bool changed;
    /* The name the outputs were claimed under, zero-padded. */
    char owner[CLAIM_NAME_LIMIT + 1];
    /* Ticks until the claim lapses. A renewed claim starts it again. */
    uint16_t timeout;
    /* Ticks until the next DirectInput report that was asked for without a
     * claim. */
    uint16_t interval;
} ControlClaim;

bool third_party_active(void);
bool dinput_due(void);
void revoke_control(void);
void control_tick(void);
bool control_notice(uint8_t *reply);

#endif
