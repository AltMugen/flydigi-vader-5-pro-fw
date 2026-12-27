#include "protocol/control_claim.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "system/settings.h"
#include <string.h>

enum {
    CONTROL_TIMEOUT = 60000, /* ticks a claim lasts without being renewed */
    DINPUT_INTERVAL = 9,     /* ticks skipped between unclaimed DirectInput reports */
    CLAIM_NAME_LIMIT = 22    /* bytes of a name that are kept and compared */
};

/* What is known about the claim on the outputs. */
static struct {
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
} claim;

/* Who drives the outputs, as the answer to CMD_GET_CONTROL and unasked when it
 * changes. */
typedef struct __attribute__((packed)) {
    uint8_t claimed;
    uint8_t unknown[3]; /* always zero */
    uint8_t allowed;    /* the setting lets a program claim them */
} ControlState;

_Static_assert(sizeof(ControlState) == 5, "control state");

static ControlState control_state(void)
{
    return (ControlState){.claimed = claim.claimed, .allowed = settings()->global.third_party != 0};
}

int get_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    ControlState state = control_state();
    return reply_data(CMD_GET_CONTROL, &state, sizeof(state), reply);
}

int set_dinput(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2 || claim.claimed)
        return 0;
    uint8_t enabled = data[1]; /* the byte before it is not read */
    if (enabled <= 1) {
        claim.dinput = enabled != 0;
        trace_log("0x11 dinput=%u", claim.dinput);
    }
    return 0;
}

static bool matches_owner(const uint8_t *name, uint8_t length)
{
    if (length > CLAIM_NAME_LIMIT)
        length = CLAIM_NAME_LIMIT;
    if (memcmp(claim.owner, name, length) != 0)
        return false;
    if (length < CLAIM_NAME_LIMIT && claim.owner[length])
        return false;
    return true;
}

bool control_is_renewal(const uint8_t *data, uint8_t size)
{
    return size && data[0] && claim.claimed && settings()->global.third_party &&
           matches_owner(data + 1, size - 1);
}

static inline void release_control(void)
{
    claim.claimed = false;
    memset(claim.owner, 0, sizeof(claim.owner));
    claim.timeout = 0;
    claim.changed = true;
}

int set_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return reply_status(CMD_SET_CONTROL, REPLY_BAD_LENGTH, reply);
    uint8_t result[2] = {0}; /* whether it was done, and a byte that stays zero */
    bool take = data[0] != 0;
    const uint8_t *name = data + 1;
    uint8_t length = size - 1;
    if (!take) {
        if (!claim.claimed || matches_owner(name, length)) {
            release_control();
            result[0] = 1;
        }
    } else {
        uint8_t copy = length > CLAIM_NAME_LIMIT ? CLAIM_NAME_LIMIT : length;
        if (settings()->global.third_party && (!claim.claimed || matches_owner(name, length))) {
            memset(claim.owner, 0, sizeof(claim.owner));
            if (length)
                memcpy(claim.owner, name, copy);
            else
                memcpy(claim.owner, "UNKNOWN", 7);
            claim.claimed = true;
            claim.timeout = CONTROL_TIMEOUT;
            claim.changed = true;
            result[0] = 1;
        }
    }
    return reply_data(CMD_SET_CONTROL, result, sizeof(result), reply);
}

bool third_party_active(void)
{
    return claim.claimed;
}

/* Whether this tick sends a DirectInput report: every tick under a claim,
 * every tenth when the host only asked for the reports. */
bool dinput_due(void)
{
    if (claim.claimed) {
        claim.interval = 0;
        return true;
    }
    if (!claim.dinput) {
        claim.interval = 0;
        return false;
    }
    if (claim.interval) {
        --claim.interval;
        return false;
    }
    claim.interval = DINPUT_INTERVAL;
    return true;
}

void revoke_control(void)
{
    if (claim.claimed) {
        release_control();
        trace_log("3P revoke");
    }
}

void control_tick(void)
{
    if (claim.timeout && !--claim.timeout && claim.claimed) {
        claim.claimed = false;
        memset(claim.owner, 0, sizeof(claim.owner));
        claim.changed = true;
        trace_log("3P timeout");
    }
}

bool control_notice(uint8_t *reply)
{
    if (!claim.changed)
        return false;
    claim.changed = false;
    ControlState state = control_state();
    build_reply(CMD_DINPUT_REPORTS, REPLY_OK, &state, sizeof(state), reply);
    return true;
}
