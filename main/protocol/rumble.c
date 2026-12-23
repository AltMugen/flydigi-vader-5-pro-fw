#include "protocol/rumble.h"
#include "base/clock.h"
#include "base/ram_code.h"
#include "base/trace.h"
#include "base/wire.h"
#include "haptics/commands.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "system/status.h"
#include <stdbool.h>
#include <stddef.h>

enum {
    V2_HOLD_MS = 2250,       /* SDL refreshes every 2 seconds; finite lost-stop guard */
    HOLD_TICKS = 100,        /* how long a rumble level lasts without a new request */
    STARTUP_DELAY_MS = 1500, /* no rumble this soon after power-on */
    TRACED_RUMBLE = 64,      /* every 64th rumble request is traced */
    TRACED_TIMED = 250       /* every 250th timed request is traced */
};

/* The payload of CMD_VIBRATION. */
typedef struct {
    uint8_t left, right;
    uint8_t lt, rt;
} VibrationRequest;

/* The whole CMD_XINPUT_RUMBLE frame. */
typedef struct {
    uint8_t sync[2], command;
    uint8_t low_frequency, high_frequency; /* for the left and the right grip */
    uint8_t unused[26];
    uint8_t checksum;
} RumbleFrame;

_Static_assert(sizeof(VibrationRequest) == 4 && sizeof(RumbleFrame) == REPORT_SIZE,
               "rumble requests");

/* The shortest payloads of CMD_HAPTIC_STREAM, a flags byte and 24 samples,
 * and of CMD_HAPTIC_MODE. */
enum { STREAM_PACKET_SIZE = 25, MOTOR_REQUEST_SIZE = 3 };

/* The rumble levels the host asked for. The host's requests and
 * clear_output() write them; rumble_update() counts the hold down and copies
 * them into the tick's inputs. */
static struct {
    /* The inputs of the tick that rumble_update() last saw. A new level is
     * written into them at once. */
    Inputs *inputs;
    uint8_t left, right, lt, rt;
    bool direct;
    uint32_t v2_start;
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

static void copy_levels(Inputs *inputs)
{
    if (!inputs)
        return;
    inputs->feedback.left = rumble.left;
    inputs->feedback.right = rumble.right;
    inputs->feedback.lt = rumble.lt;
    inputs->feedback.rt = rumble.rt;
    inputs->feedback.direct_triggers = rumble.direct;
}

void clear_output(void)
{
    rumble.hold = 0;
    rumble.left = rumble.right = rumble.lt = rumble.rt = 0;
    /* Retain V2 selection while silent: the curve must not turn zero into
     * a mirrored effect. A subsequent BA explicitly chooses legacy. */
    copy_levels(rumble.inputs);
}

static void request_levels(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt, bool direct)
{
    if (power_state() == DEVICE_STANDBY || !device_status()->active) {
        clear_output();
        return;
    }
    if ((left || right || lt || rt) && ticks() < STARTUP_DELAY_MS)
        return;
    rumble.left = left;
    rumble.right = right;
    rumble.lt = lt;
    rumble.rt = rt;
    rumble.direct = direct;
    if (direct) {
        rumble.v2_start = ticks();
        rumble.hold = 0;
    } else {
        rumble.hold = HOLD_TICKS;
    }
    copy_levels(rumble.inputs);
}

RAM_CODE void rumble_update(Inputs *inputs)
{
    rumble.inputs = inputs;
    if (!device_status()->active || power_state() == DEVICE_STANDBY)
        clear_output();
    if (rumble.direct) {
        if ((rumble.left || rumble.right || rumble.lt || rumble.rt) &&
            (uint32_t)(ticks() - rumble.v2_start) >= V2_HOLD_MS)
            clear_output();
    } else if (rumble.hold && !--rumble.hold) {
        rumble.left = 0;
        rumble.right = 0;
    }
    copy_levels(inputs);
}

void apply_rumble(const uint8_t *frame)
{
    const RumbleFrame *rumble_frame = (const RumbleFrame *)frame;
    request_levels(rumble_frame->low_frequency, rumble_frame->high_frequency, 0, 0, false);
}

int set_rumble(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    const VibrationRequest *request = (const VibrationRequest *)data;
    if (size < sizeof *request)
        return 0;
    bool direct = size == sizeof *request;
    request_levels(request->left, request->right, direct ? request->lt : 0,
                   direct ? request->rt : 0, direct);
    if (!(request->left | request->right | request->lt | request->rt)) {
        rumble.trace_next = true;
        rumble.requests = 0;
    } else if (rumble.trace_next || ++rumble.requests >= TRACED_RUMBLE) {
        rumble.requests = 0;
        rumble.trace_next = false;
        trace_log("M12 %u,%u,%u,%u", request->left, request->right, request->lt, request->rt);
    }
    return 0;
}

int timed_feedback(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < STREAM_PACKET_SIZE)
        return 0;
    timed_motor(data);
    if (++rumble.timed_requests >= TRACED_TIMED) {
        rumble.timed_requests = 0;
        /* d was whether a motor output was busy; none can be. */
        trace_log("M57 d=%u", 0u);
    }
    return 0;
}

int set_motor(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < MOTOR_REQUEST_SIZE)
        return reply_status(CMD_HAPTIC_MODE, REPLY_BAD_LENGTH, reply);
    HapticStatus rc = motor_control(data, size);
    uint8_t area = data[0], target = data[1], mode = data[2];
    trace_log("MOT53 area=%u target=%02X mode=%u rc=%d", area, target, mode, rc);
    return reply_status(CMD_HAPTIC_MODE, rc == HAPTIC_OK ? REPLY_OK : REPLY_BAD_VALUE, reply);
}
