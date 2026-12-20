#include "protocol/rumble.h"
#include "base/clock.h"
#include "base/trace.h"
#include "base/wire.h"
#include "haptics/commands.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "system/power_state.h"
#include "system/status.h"
#include <stdbool.h>
#include <stddef.h>

enum {
    HOLD_TICKS = 100,        /* how long a rumble level lasts without a new request */
    STARTUP_DELAY_MS = 1500, /* no rumble this soon after power-on */
    TRACED_RUMBLE = 64,      /* every 64th rumble request is traced */
    TRACED_TIMED = 250       /* every 250th timed request is traced */
};

/* The rumble levels the host asked for. The host's requests and
 * clear_output() write them; rumble_update() counts the hold down and copies
 * them into the tick's inputs. */
static struct {
    /* The inputs of the tick that rumble_update() last saw. A new level is
     * written into them at once. */
    Inputs *inputs;
    uint8_t left, right;
    /* Ticks until the levels fall back to 0. */
    uint16_t hold;
    /* The next non-zero rumble request is traced. Set by a request of all
     * zeroes. */
    bool trace_next;
    /* Rumble requests since the last traced one. */
    uint8_t requests;
    /* Timed requests since the last traced one. */
    uint16_t timed_requests;
} rumble = {.trace_next = true};

void clear_output(void)
{
    rumble.hold = 0;
    rumble.left = 0;
    rumble.right = 0;
    if (rumble.inputs) {
        rumble.inputs->feedback.left = 0;
        rumble.inputs->feedback.right = 0;
    }
}

static void set_levels(uint8_t left, uint8_t right)
{
    if ((left || right) && ticks() < STARTUP_DELAY_MS)
        return;
    rumble.hold = HOLD_TICKS;
    rumble.left = left;
    rumble.right = right;
    if (rumble.inputs) {
        rumble.inputs->feedback.left = left;
        rumble.inputs->feedback.right = right;
    }
}

void rumble_update(Inputs *inputs)
{
    rumble.inputs = inputs;
    if (!device_status()->active || power_state() == DEVICE_STANDBY)
        clear_output();
    if (rumble.hold && !--rumble.hold) {
        rumble.left = 0;
        rumble.right = 0;
    }
    if (inputs) {
        inputs->feedback.left = rumble.left;
        inputs->feedback.right = rumble.right;
    }
}

static void request_levels(uint8_t left, uint8_t right)
{
    if (power_state() == DEVICE_STANDBY || !device_status()->active) {
        clear_output();
        return;
    }
    set_levels(left, right);
}

void apply_rumble(const uint8_t *frame)
{
    if (!frame)
        return;
    request_levels(frame[3], frame[4]);
}

int set_rumble(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 4)
        return 0;
    request_levels(data[0], data[1]);
    if (!(data[0] | data[1] | data[2] | data[3])) {
        rumble.trace_next = true;
        rumble.requests = 0;
    } else if (rumble.trace_next || ++rumble.requests >= TRACED_RUMBLE) {
        rumble.requests = 0;
        rumble.trace_next = false;
        trace_log("M12 %u,%u,%u,%u", data[0], data[1], data[2], data[3]);
    }
    return 0;
}

int timed_feedback(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 25)
        return 0;
    timed_motor(data);
    if (++rumble.timed_requests >= TRACED_TIMED) {
        rumble.timed_requests = 0;
        trace_log("M57 d=%u", motor_playing());
    }
    return 0;
}

int set_motor(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 3) {
        build_reply(CMD_HAPTIC_MODE, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    HapticStatus rc = motor_control(data, size);
    trace_log("MOT53 area=%u target=%02X mode=%u rc=%d", data[0], data[1], data[2], rc);
    build_reply(CMD_HAPTIC_MODE, rc != HAPTIC_OK, NULL, 0, reply);
    return REPORT_SIZE;
}
