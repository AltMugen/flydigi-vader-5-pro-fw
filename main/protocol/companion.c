#include "protocol/companion.h"
#include "base/wire.h"
#include "display/board_output.h"
#include "base/buttons.h"
#include "mapping/pad_keys.h"
#include "protocol/transport.h"
#include "system/change_queue.h"
#include "system/companion_power.h"
#include "system/device.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

enum {
    AXIS_CENTER = 127,    /* a stick at rest, in the report's eight bits */
    TRIGGER_PRESSED = 128 /* the travel from which a mapped trigger is a button */
};

/* The code of the stick resolution in INPUT_STICK_BITS. A setting that names
 * no bit count but a code is passed on. */
static uint8_t resolution(void)
{
    uint8_t bits = settings()->global.stick_bits;
    switch (bits) {
        case 8:
            return 1;
        case 10:
            return 2;
        case 12:
            return 3;
        case 9:
            return 4;
        case 11:
            return 5;
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            return bits;
        default:
            return 2;
    }
}

static void send_input_request(uint8_t type, uint8_t value)
{
    uint8_t bytes[REPORT_SIZE] = {0};
    InputFrame *frame = (InputFrame *)bytes;
    start_frame(bytes, CMD_INPUT);
    frame->type = type;
    frame->value = value;
    finish_frame(bytes);
    send_priority(bytes);
}

/* In radio mode the companion drops its saved receiver ID on this request. */
void send_pairing_request(void)
{
    send_input_request(INPUT_FORGET_PEER, 0);
}

void send_resolution(void)
{
    send_input_request(INPUT_STICK_BITS, resolution());
}

/* The state of the link that the frame reports. False when it names none.
 *
 * The peer state keeps its number, and the names do not match: a receiver
 * that is paired but out of step (PEER_UNSYNCED, 0) becomes LINK_SEARCHING,
 * and no paired receiver (PEER_UNAVAILABLE, 2) becomes LINK_UNSYNCED. The
 * factory image does the same. Further on, a link that goes from
 * LINK_CONNECTED to LINK_SEARCHING silences the outputs and, where the
 * countdown applies, starts the countdown of a lost link; one that goes to
 * LINK_UNSYNCED does neither. See link_watch_update() and
 * disconnect_update(). */
static bool reported_link(const InputFrame *frame, LinkStatus *link)
{
    if (frame->link.transport == LINK_OVER_USB) {
        *link = LINK_CONNECTED;
        return true;
    }
    if (frame->link.transport != LINK_OVER_RADIO)
        return false;
    switch (frame->link.peer) {
        case PEER_SYNCED:
            *link = LINK_CONNECTED;
            return true;
        case PEER_UNAVAILABLE:
            *link = LINK_UNSYNCED;
            return true;
        case PEER_UNSYNCED:
            *link = LINK_SEARCHING;
            return true;
        default:
            return false;
    }
}

/* Stores the radio's version and takes over the state of the link. The radio
 * link counts only in a dongle mode and while the display board sees no host
 * on the cable. False when the state was not taken. */
static bool take_link_status(const InputFrame *frame)
{
    LinkStatus link;
    if (!reported_link(frame, &link))
        return false;
    set_radio_version(frame->link.version);
    if (frame->link.transport == LINK_OVER_USB) {
        request_pairing(TRANSPORT_CABLE, link);
        return true;
    }
    if (companion_mode() == COMPANION_LINK_HOST || !on_dongle(device_status()->mode))
        return false;
    request_pairing(TRANSPORT_WIRELESS, link);
    return true;
}

/* Acts on a frame the radio chip sent on its own account and turns it into
 * the answer. The result is false when the frame gets none. */
bool handle_companion(uint8_t *bytes)
{
    InputFrame *frame = (InputFrame *)bytes;
    switch (frame->type) {
        case INPUT_LINK_STATUS:
            if (!take_link_status(frame))
                return false;
            break;
        case INPUT_FORGET_PEER:
            if (frame->value == INPUT_ASK)
                memset(frame->payload, 0, sizeof frame->payload);
            break;
        case INPUT_STICK_BITS:
            if (frame->value == INPUT_ASK)
                frame->value = resolution();
            break;
        default:
            return false;
    }
    finish_frame(bytes);
    return true;
}

/* The mapped buttons are numbered as in mapping/pad_keys.h. */
static void map_buttons(Buttons *buttons, uint32_t keys)
{
    buttons->up = keys >> PAD_DPAD_UP;
    buttons->right = keys >> PAD_DPAD_RIGHT;
    buttons->down = keys >> PAD_DPAD_DOWN;
    buttons->left = keys >> PAD_DPAD_LEFT;
    buttons->a = keys >> PAD_A;
    buttons->b = keys >> PAD_B;
    buttons->select = keys >> PAD_SELECT;
    buttons->x = keys >> PAD_X;
    buttons->y = keys >> PAD_Y;
    buttons->start = keys >> PAD_START;
    buttons->lb = keys >> PAD_LB;
    buttons->rb = keys >> PAD_RB;
    buttons->ls = keys >> PAD_LS;
    buttons->rs = keys >> PAD_RS;
}

/* A Switch has A and B, and X and Y, the other way round. */
static void swap_faces(Buttons *buttons, ConnectionMode mode)
{
    if (mode != CONNECTION_SWITCH)
        return;
    const uint32_t faces = (1u << GP_A) | (1u << GP_B) | (1u << GP_X) | (1u << GP_Y);
    uint32_t swap = buttons->mask & faces;
    buttons->mask &= ~faces;
    buttons->mask |= ((swap << 1) & (1u << GP_B)) | ((swap >> 1) & (1u << GP_A)) |
                     ((swap << 1) & (1u << GP_Y)) | ((swap >> 1) & (1u << GP_X));
}

static void store_sticks(CompanionOutput *out, const int16_t *axes)
{
    out->axes[0] = (axes[0] + 32768) >> 8;
    out->axes[1] = 255 - ((axes[1] + 32768) >> 8);
    out->axes[2] = (axes[2] + 32768) >> 8;
    out->axes[3] = 255 - ((axes[3] + 32768) >> 8);
}

static void queue_report(Inputs *inputs, CompanionOutput *out)
{
    out->percent = device_status()->percent;
    inputs->output = *out;
    inputs->output_ready = 1;
}

/* The controller's own state, for the mode that maps nothing. Any travel of a
 * trigger counts as a press. */
static void fill_raw_report(CompanionOutput *out, const Controls *controls)
{
    Buttons buttons = controls->buttons;
    store_sticks(out, controls->sticks);
    out->lt = controls->lt;
    out->rt = controls->rt;
    buttons.lt = out->lt != 0;
    buttons.rt = out->rt != 0;
    memcpy(out->buttons, buttons.bytes, sizeof out->buttons);

    if (controls->imu_valid) {
        memcpy(out->gyro, controls->gyro, sizeof out->gyro);
        memcpy(out->accel, controls->accel, sizeof out->accel);
    }
}

/* What the mapping made of it. A trigger is pressed from half its travel, and
 * the motion is the raw sample turned to the companion's axes. */
static void fill_mapped_report(CompanionOutput *out, const Inputs *inputs, ConnectionMode mode)
{
    const Controls *controls = &inputs->controls;
    const MappedControls *mapped = &controls->mapped;
    Buttons buttons = controls->buttons;
    map_buttons(&buttons, mapped->buttons);
    if (mode == CONNECTION_BLUETOOTH &&
        (settings()->global.xinput_home != 1 || (controls->buttons.mask & (1u << GP_MENU))))
        buttons.home = 0;
    swap_faces(&buttons, mode);
    store_sticks(out, mapped->sticks);
    out->lt = mapped->lt;
    out->rt = mapped->rt;
    buttons.lt = out->lt >= TRIGGER_PRESSED;
    buttons.rt = out->rt >= TRIGGER_PRESSED;
    memcpy(out->buttons, buttons.bytes, sizeof out->buttons);

    if (controls->imu_valid) {
        const RawSample *sample = &inputs->raw;
        out->gyro[0] = sample->gyro[2];
        out->gyro[1] = sample->gyro[1];
        out->gyro[2] = (int16_t)(-sample->gyro[0]);
        out->accel[0] = sample->accel[1];
        out->accel[1] = sample->accel[0];
        out->accel[2] = sample->accel[2];
    }
}

/* Events of the display board are not used here; the queue is emptied so that
 * they do not pile up. */
static void drop_display_events(void)
{
    while (display_event_pending()) {
        uint8_t type, length, data[4];
        if (!take_display_event(&type, data, sizeof data, &length))
            break;
    }
}

void companion_reports_update(Inputs *inputs)
{
    ConnectionMode mode = device_status()->mode;
    if (!inputs)
        return;
    const Controls *controls = &inputs->controls;
    bool raw = mode == CONNECTION_FLASHPLAY;
    bool ready = raw ? controls->axes_valid || controls->buttons_valid : controls->mapped.valid;
    if (!ready)
        return;

    CompanionOutput out;
    memset(&out, 0, sizeof out);
    if (device_status()->flags) {
        memset(out.axes, AXIS_CENTER, sizeof out.axes);
        queue_report(inputs, &out);
        return;
    }
    if (raw)
        fill_raw_report(&out, controls);
    else
        fill_mapped_report(&out, inputs, mode);
    queue_report(inputs, &out);
    drop_display_events();
}
