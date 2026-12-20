#include "protocol/protocol.h"
#include "driver/delay.h"
#include "protocol/command.h"
#include "protocol/companion.h"
#include "protocol/events.h"
#include "protocol/factory_commands.h"
#include "protocol/key_events.h"
#include "protocol/keyboard.h"
#include "protocol/notices.h"
#include "protocol/output.h"
#include "protocol/profiles.h"
#include "protocol/reports.h"
#include "protocol/signals.h"
#include "protocol/snapshot.h"
#include "protocol/test_stream.h"
#include "protocol/trace.h"
#include "protocol/transfer.h"
#include "protocol/transport.h"
#include "system/factory.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

enum { FEEDBACK_HOLD = 100, STARTUP_DELAY = 1500 };

static Inputs *current;
static uint8_t left, right;
static uint16_t timeout;

void protocol_init(void)
{
    trace_init();
    key_events_init();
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

static void receive_command(void)
{
    uint8_t request[REPORT_SIZE];
    if (!peek_frame(request))
        return;
    FrameKind kind = classify_frame(request);
    /* Leave the command queued until its reply can be sent. */
    if (kind == FRAME_COMMAND && send_capacity(0) <= 0)
        return;
    reset_inactivity();
    if (!poll_frame(request))
        return;

    if (kind == FRAME_IGNORED)
        return;
    if (kind == FRAME_RUMBLE) {
        apply_rumble(request);
        return;
    }

    uint8_t reply[REPORT_SIZE];
    memset(reply, 0, sizeof(reply));
    if (dispatch_command(request, reply)) {
        reply[REPORT_SIZE - 1] = frame_checksum(reply);
        post_frame(0, reply, 1);
    }
}

/* What waits for room in the normal queue goes out in this order, one frame
 * of each per tick: a chunk of a large reply, a frame of a test stream, a key
 * event, the notice that control of the outputs changed hands, a line of
 * trace. A running transfer holds back everything behind it, and a running
 * stream holds back the last three. Transfers and streams are served even on
 * ticks without a new input frame. */
static void send_buffered(bool transfer, bool stream)
{
    uint8_t frame[REPORT_SIZE];
    int space = send_capacity(0);

    if (space > 0 && transfer_poll(frame, sizeof(frame)) == REPORT_SIZE) {
        post_frame(0, frame, 1);
        --space;
    }
    if (transfer)
        return;
    if (space > 0 && stream_poll(frame, REPORT_SIZE) == REPORT_SIZE) {
        post_frame(0, frame, 1);
        --space;
    }
    if (stream)
        return;
    if (space > 0 && event_poll(frame, REPORT_SIZE)) {
        post_frame(0, frame, 1);
        --space;
    }
    if (space > 0 && control_notice(frame)) {
        post_frame(0, frame, 1);
        --space;
    }
    if (space > 0 && trace_read(settings()->global.suppress_trace, frame, REPORT_SIZE))
        post_frame(0, frame, 1);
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
    factory_mouse_read(NULL, &x, &y);
    Inputs mouse;
    memset(&mouse, 0, sizeof(mouse));
    mouse.controls.mapped.valid = 1;
    mouse.controls.keyboard.flags = MOUSE;
    mouse.controls.keyboard.dx = x;
    mouse.controls.keyboard.dy = y;
    if (build_xinput(frame, &mouse))
        post_frame(0, frame, 0);
}

static void send_input(Inputs *inputs, uint8_t *frame, uint8_t claimed, uint8_t dinput)
{
    if (factory_mouse_active()) {
        send_mouse(frame);
        return;
    }
    if (dinput && inputs && build_dinput(frame, inputs)) {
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

/* One tick of the protocol. Requests are answered first. Then come the frames
 * that wait in send_buffered() and the notices, which may queue behind each
 * other. The tick's own report goes out last and only into empty queues, so
 * it is the newest state when it is sent: the snapshot changes a host
 * subscribed to, or else one input report. */
void protocol_update(Inputs *inputs)
{
    update_output(inputs);
    control_tick();
    send_model_result();
    receive_command();
    process_signals();
    transfer_tick();

    bool transfer = transfer_active();
    bool stream = stream_active();
    send_buffered(transfer, stream);
    if (!transfer && !stream) {
        send_notice();
        send_mapping_notice();
        report_key_events(inputs);
    }

    if (send_depth(0) > 0 || send_depth(1) > 0)
        return;
    if (power_state() == DEVICE_STANDBY || transfer)
        return;

    uint8_t changes[REPORT_SIZE];
    if (poll_snapshots(changes, sizeof(changes))) {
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
