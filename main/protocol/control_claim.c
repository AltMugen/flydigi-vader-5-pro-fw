#include "protocol/control_claim.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "system/settings.h"
#include <string.h>

enum {
    CONTROL_TIMEOUT = 60000, /* ticks a claim lasts without being renewed */
    DINPUT_INTERVAL = 9      /* ticks skipped between unclaimed DirectInput reports */
};

static ControlClaim claim;

int get_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint8_t state[5] = {0};
    state[0] = claim.claimed;
    state[4] = settings()->global.third_party != 0;
    build_reply(CMD_GET_CONTROL, 0, state, sizeof(state), reply);
    return REPORT_SIZE;
}

int set_dinput(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2 || !data || claim.claimed)
        return 0;
    if (data[1] <= 1) {
        claim.dinput = data[1] != 0;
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

static inline void release_control(void)
{
    claim.claimed = false;
    memset(claim.owner, 0, sizeof(claim.owner));
    claim.timeout = 0;
    claim.changed = true;
}

int set_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint8_t result[2] = {0};
    if (!size || !data) {
        build_reply(CMD_SET_CONTROL, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    const uint8_t *name = data + 1;
    uint8_t length = size - 1;
    if (!data[0]) {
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
    build_reply(CMD_SET_CONTROL, 0, result, sizeof(result), reply);
    return REPORT_SIZE;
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
    uint8_t state[5] = {0};
    if (!reply || !claim.changed)
        return false;
    claim.changed = false;
    state[0] = claim.claimed;
    state[4] = settings()->global.third_party != 0;
    build_reply(CMD_DINPUT_REPORTS, 0, state, sizeof(state), reply);
    return true;
}
