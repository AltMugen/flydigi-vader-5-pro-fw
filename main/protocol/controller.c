#include "controller.h"
#include "command.h"
#include "companion.h"
#include "events.h"
#include "factory.h"
#include "key_events.h"
#include "keyboard.h"
#include "transport.h"
#include "log.h"
#include "output.h"
#include "profiles.h"
#include "reports.h"
#include "signals.h"
#include "transfer.h"
#include "driver/delay.h"
#include "system/factory.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

enum { RUMBLE_COMMAND = 0xba, FEEDBACK_HOLD = 100, STARTUP_DELAY = 1500 };

static Inputs *current;
static uint8_t left, right;
static uint16_t timeout;

void protocol_init(void)
{
    trace_init();
    key_events_init();
    register_key_events();
    init_commands();
}

void set_output(uint8_t l, uint8_t r)
{
    if ((l || r) && ticks() < STARTUP_DELAY)
        return;
    timeout = FEEDBACK_HOLD;
    left = l;
    right = r;
    if (current) {
        current->feedback_left = l;
        current->feedback_right = r;
    }
}

void clear_output(void)
{
    timeout = 0;
    left = 0;
    right = 0;
    if (current) {
        current->feedback_left = 0;
        current->feedback_right = 0;
    }
}

static void update_output(Inputs *inputs)
{
    current = inputs;
    if (!device_status()->active || power_state() == DEVICE_STANDBY)
        clear_output();
    if (timeout && !--timeout) {
        left = 0;
        right = 0;
    }
    if (inputs) {
        inputs->feedback_left = left;
        inputs->feedback_right = right;
    }
}

static int has_header(const uint8_t *frame)
{
    return has_sync(frame);
}

static bool needs_reply(const uint8_t *frame)
{
    if (!has_header(frame))
        return false;
    uint8_t cmd = frame[2];
    return cmd != CMD_INPUT && cmd != CMD_DINPUT && cmd != RUMBLE_COMMAND && cmd != 0xd0;
}

static void receive_command(void)
{
    uint8_t request[REPORT_SIZE];
    if (!peek_frame(request))
        return;
    /* Leave the command queued until its reply can be sent. */
    if (needs_reply(request) && send_capacity(0) <= 0)
        return;
    reset_inactivity();
    if (!poll_frame(request))
        return;

    uint8_t reply[REPORT_SIZE];
    memset(reply, 0, sizeof(reply));
    uint8_t command = request[2];
    if (has_header(request) && command >= 0xd0) {
        if (command == 0xd0)
            return;
    } else if (has_header(request) && command == RUMBLE_COMMAND) {
        apply_rumble(request);
        return;
    }

    if (dispatch_command(request, reply)) {
        reply[REPORT_SIZE - 1] = frame_checksum(reply);
        post_frame(0, reply, 1);
    }
}

static bool idle(uint8_t busy)
{
    if (busy)
        return false;
    return true;
}

static bool has_slots(int space)
{
    if (space <= 0)
        return false;
    return true;
}

static bool can_notify(int transfer, uint8_t stream)
{
    if (transfer <= 0)
        return idle(stream);
    return false;
}

static int send_event(int space, uint8_t *frame)
{
    if (!space)
        return 0;
    if (event_poll(frame, REPORT_SIZE)) {
        post_frame(0, frame, 1);
        return space - 1;
    }
    return space;
}

static int read_stream(uint8_t *frame)
{
    if (stream_poll(frame, REPORT_SIZE) == REPORT_SIZE)
        return REPORT_SIZE;
    return 0;
}

static int send_control_notice(uint8_t *frame)
{
    if (control_notice(frame)) {
        post_frame(0, frame, 1);
        return REPORT_SIZE;
    }
    return 0;
}

static int read_trace(uint8_t *frame)
{
    if (trace_read(settings()->global.suppress_trace, frame, REPORT_SIZE))
        return REPORT_SIZE;
    return 0;
}

static void send_background(int space, uint8_t *frame)
{
    space = send_event(space, frame);
    if (space > 0)
        space -= send_control_notice(frame) / REPORT_SIZE;
    if (space > 0 && read_trace(frame))
        post_frame(0, frame, 1);
}

/* Transfers and test streams take priority even on ticks without a new frame. */
static void send_buffered(uint8_t transfer, uint8_t stream)
{
    int space = send_capacity(0);
    uint8_t frame[REPORT_SIZE];
    if (space > 0) {
        if (transfer_poll(frame, sizeof(frame)) == REPORT_SIZE) {
            post_frame(0, frame, 1);
            --space;
        }
        if (idle(transfer)) {
            if (has_slots(space) && read_stream(frame)) {
                post_frame(0, frame, 1);
                --space;
            }
            if (idle(stream))
                send_background(space, frame);
        }
    }
}

static void send_neutral(uint8_t *frame, uint8_t claimed, uint8_t dinput)
{
    Inputs empty;
    memset(&empty, 0, sizeof(empty));
    empty.controls.mapped.valid = 1;
    if ((dinput && build_dinput(frame, &empty)) || (!claimed && build_xinput(frame, &empty)))
        post_frame(0, frame, 0);
}

static void send_mouse(uint8_t *frame)
{
    int16_t x, y;
    read_test_mouse(NULL, &x, &y);
    Inputs mouse;
    memset(&mouse, 0, sizeof(mouse));
    mouse.controls.mapped.valid = 1;
    mouse.controls.keyboard.flags = MOUSE;
    mouse.controls.keyboard.dx = x;
    mouse.controls.keyboard.dy = y;
    if (build_xinput(frame, &mouse))
        post_frame(0, frame, 0);
}

static bool priority_pending(void)
{
    if (send_depth(1) > 0)
        return true;
    return false;
}

static bool allow_dinput(uint8_t due, const Inputs *inputs)
{
    if (!due)
        return false;
    return inputs != NULL;
}

static void send_input(Inputs *inputs, uint8_t *frame, uint8_t claimed, uint8_t dinput)
{
    if (test_mouse_active()) {
        send_mouse(frame);
        return;
    }
    if (allow_dinput(dinput, inputs) && build_dinput(frame, inputs)) {
        post_frame(0, frame, 0);
        return;
    }
    if (claimed || !inputs)
        return;

    KeyboardMouse kb;
    Inputs override;
    uint8_t pending = take_keyboard(&kb);
    if (pending || website_shortcut(&kb)) {
        override = *inputs;
        override.controls.keyboard = kb;
        override.controls.mapped.valid = 1;
        inputs = &override;
        pending = 1;
    }
    if (build_xinput(frame, inputs))
        post_frame(0, frame, pending);
}

void protocol_update(Inputs *inputs)
{
    update_output(inputs);
    control_tick();
    send_model_result();
    receive_command();
    process_signals();
    transfer_tick();

    uint8_t transfer = transfer_active();
    uint8_t stream = stream_active();
    send_buffered(transfer, stream);
    if (can_notify(transfer, stream)) {
        send_notice();
        send_mapping_notice();
        report_key_events(inputs);
    }

    if (send_depth(0) > 0 || priority_pending())
        return;
    if (power_state() == DEVICE_STANDBY || !idle(transfer))
        return;

    uint8_t changes[REPORT_SIZE];
    if (report_changes(changes, sizeof(changes))) {
        post_frame(0, changes, 0);
    } else {
        uint8_t frame[REPORT_SIZE];
        uint8_t claimed = third_party_active();
        uint8_t dinput = dinput_due();
        if (device_status()->flags)
            send_neutral(frame, claimed, dinput);
        else
            send_input(inputs, frame, claimed, dinput);
    }
}
