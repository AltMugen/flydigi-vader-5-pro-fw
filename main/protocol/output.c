#include "output.h"
#include "command.h"
#include "protocol/trace.h"
#include "haptics/commands.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

enum { NAME_LIMIT = 22, CONTROL_TIMEOUT = 60000 };

static uint8_t claimed, dinput, changed;
static char owner[NAME_LIMIT + 1];
static uint16_t timeout, interval, timed_reports;
static uint8_t reports;
static uint8_t first = 1;

static int get_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint8_t state[5] = {0};
    state[0] = claimed;
    state[4] = settings()->global.third_party != 0;
    build_reply(CMD_GET_CONTROL, 0, state, sizeof(state), reply);
    return REPORT_SIZE;
}

static int timed_feedback(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 25)
        return 0;
    timed_motor(data);
    if (++timed_reports >= 250) {
        timed_reports = 0;
        trace_log("M57 d=%u", motor_playing());
    }
    return 0;
}

static int set_dinput(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2 || !data || claimed)
        return 0;
    if (data[1] <= 1) {
        dinput = data[1];
        trace_log("0x11 dinput=%u", dinput);
    }
    return 0;
}

static int set_motor(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 3) {
        build_reply(CMD_HAPTIC_MODE, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    int rc = motor_control(data, size);
    trace_log("MOT53 area=%u target=%02X mode=%u rc=%d", data[0], data[1], data[2], rc);
    build_reply(CMD_HAPTIC_MODE, rc != 0, NULL, 0, reply);
    return REPORT_SIZE;
}

static void rumble(uint8_t left, uint8_t right)
{
    if (power_state() == DEVICE_STANDBY || !device_status()->active) {
        clear_output();
        return;
    }
    set_output(left, right);
}

static int set_rumble(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 4)
        return 0;
    rumble(data[0], data[1]);
    if (!(data[0] | data[1] | data[2] | data[3])) {
        first = 1;
        reports = 0;
    } else if (first || ++reports >= 64) {
        reports = 0;
        first = 0;
        trace_log("M12 %u,%u,%u,%u", data[0], data[1], data[2], data[3]);
    }
    return 0;
}

static uint8_t matches_owner(const uint8_t *name, uint8_t length)
{
    if (length > NAME_LIMIT)
        length = NAME_LIMIT;
    if (memcmp(owner, name, length) != 0)
        return 0;
    if (length < NAME_LIMIT && owner[length])
        return 0;
    return 1;
}

static inline void release_control(void)
{
    claimed = 0;
    memset(owner, 0, sizeof(owner));
    timeout = 0;
    changed = 1;
}

static int set_control(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint8_t result[2] = {0};
    if (!size || !data) {
        build_reply(CMD_SET_CONTROL, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    const uint8_t *name = data + 1;
    uint8_t length = size - 1;
    if (!data[0]) {
        if (!claimed || matches_owner(name, length)) {
            release_control();
            result[0] = 1;
        }
    } else {
        uint8_t copy = length > NAME_LIMIT ? NAME_LIMIT : length;
        if (settings()->global.third_party && (!claimed || matches_owner(name, length))) {
            memset(owner, 0, sizeof(owner));
            if (length)
                memcpy(owner, name, copy);
            else
                memcpy(owner, "UNKNOWN", 7);
            claimed = 1;
            timeout = CONTROL_TIMEOUT;
            changed = 1;
            result[0] = 1;
        }
    }
    build_reply(CMD_SET_CONTROL, 0, result, sizeof(result), reply);
    return REPORT_SIZE;
}

void register_output_commands(void)
{
    register_command(CMD_GET_CONTROL, get_control);
    register_command(CMD_DINPUT_REPORTS, set_dinput);
    register_command(CMD_VIBRATION, set_rumble);
    register_command(CMD_SET_CONTROL, set_control);
    register_command(CMD_HAPTIC_MODE, set_motor);
    register_command(CMD_HAPTIC_STREAM, timed_feedback);
}

uint8_t third_party_active(void)
{
    return claimed;
}

uint8_t dinput_due(void)
{
    if (claimed) {
        interval = 0;
        return 1;
    }
    if (!dinput) {
        interval = 0;
        return 0;
    }
    if (interval) {
        --interval;
        return 0;
    }
    interval = 9;
    return 1;
}

void revoke_control(void)
{
    if (claimed) {
        release_control();
        trace_log("3P revoke");
    }
}

void control_tick(void)
{
    if (timeout && !--timeout && claimed) {
        claimed = 0;
        memset(owner, 0, sizeof(owner));
        changed = 1;
        trace_log("3P timeout");
    }
}

uint8_t control_notice(uint8_t *reply)
{
    uint8_t state[5] = {0};
    if (!reply || !changed)
        return 0;
    changed = 0;
    state[0] = claimed;
    state[4] = settings()->global.third_party != 0;
    build_reply(CMD_DINPUT_REPORTS, 0, state, sizeof(state), reply);
    return 1;
}

void apply_rumble(const uint8_t *frame)
{
    if (!frame)
        return;
    rumble(frame[3], frame[4]);
}
