#include "protocol/protocol.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/companion.h"
#include "protocol/control_claim.h"
#include "protocol/events.h"
#include "protocol/factory_commands.h"
#include "protocol/key_events.h"
#include "protocol/keyboard.h"
#include "protocol/notices.h"
#include "protocol/profiles.h"
#include "protocol/reports.h"
#include "protocol/rumble.h"
#include "protocol/signals.h"
#include "protocol/snapshot.h"
#include "protocol/test_stream.h"
#include "protocol/trace.h"
#include "protocol/transfer.h"
#include "protocol/transport.h"
#include "system/factory.h"
#include "system/power_state.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

void protocol_init(void)
{
    trace_init();
    key_events_init();
}

static void receive_command(void)
{
    uint8_t request[REPORT_SIZE];
    if (!peek_frame(request))
        return;
    FrameKind kind = classify_frame(request);
    /* Leave the command queued until its reply can be sent. */
    if (kind == FRAME_COMMAND && send_capacity(false) <= 0)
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
        send_reply(reply);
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
    int space = send_capacity(false);

    if (space > 0 && transfer_poll(frame, sizeof(frame)) == REPORT_SIZE) {
        send_reply(frame);
        --space;
    }
    if (transfer)
        return;
    if (space > 0 && stream_poll(frame, REPORT_SIZE) == REPORT_SIZE) {
        send_reply(frame);
        --space;
    }
    if (stream)
        return;
    if (space > 0 && event_poll(frame, REPORT_SIZE)) {
        send_reply(frame);
        --space;
    }
    if (space > 0 && control_notice(frame)) {
        send_reply(frame);
        --space;
    }
    if (space > 0 && trace_read(settings()->global.suppress_trace, frame, REPORT_SIZE))
        send_reply(frame);
}

static void send_neutral(uint8_t *frame, bool claimed, bool dinput)
{
    Inputs empty;
    memset(&empty, 0, sizeof(empty));
    empty.controls.mapped.valid = 1;
    if ((dinput && build_dinput(frame, &empty)) || (!claimed && build_xinput(frame, &empty)))
        send_report(frame);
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
        send_report(frame);
}

static void send_input(Inputs *inputs, uint8_t *frame, bool claimed, bool dinput)
{
    if (factory_mouse_active()) {
        send_mouse(frame);
        return;
    }
    if (dinput && inputs && build_dinput(frame, inputs)) {
        send_report(frame);
        return;
    }
    if (claimed || !inputs)
        return;

    KeyboardMouse kb;
    Inputs override;
    bool keys = take_keyboard(&kb) || website_shortcut(&kb);
    if (keys) {
        override = *inputs;
        override.controls.keyboard = kb;
        override.controls.mapped.valid = 1;
        inputs = &override;
    }
    if (!build_xinput(frame, inputs))
        return;
    /* A report with key presses is not dropped behind a queued frame. */
    if (keys)
        send_reply(frame);
    else
        send_report(frame);
}

/* One tick of the protocol. Requests are answered first. Then come the frames
 * that wait in send_buffered() and the notices, which may queue behind each
 * other. The tick's own report goes out last and only into empty queues, so
 * it is the newest state when it is sent: the snapshot changes a host
 * subscribed to, or else one input report. */
void protocol_update(Inputs *inputs)
{
    rumble_update(inputs);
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

    if (send_depth(false) > 0 || send_depth(true) > 0)
        return;
    if (power_state() == DEVICE_STANDBY || transfer)
        return;

    uint8_t changes[REPORT_SIZE];
    if (poll_snapshots(changes, sizeof(changes))) {
        send_report(changes);
    } else {
        uint8_t frame[REPORT_SIZE];
        bool claimed = third_party_active();
        bool dinput = dinput_due();
        if (device_status()->flags)
            send_neutral(frame, claimed, dinput);
        else
            send_input(inputs, frame, claimed, dinput);
    }
}
