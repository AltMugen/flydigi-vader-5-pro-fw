#include "protocol/reports.h"
#include "base/buttons.h"
#include "base/side.h"
#include "base/wire.h"
#include "mapping/pad_keys.h"
#include "protocol/companion.h"
#include "system/factory.h"
#include "system/settings.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static void pack_sticks(const MappedControls *restrict axes, uint16_t *sticks)
{
    sticks[1] = axes->sticks[0];
    sticks[0] = axes->sticks[1];
    sticks[3] = axes->sticks[2];
    sticks[2] = axes->sticks[3];
}

void convert_xinput(const Inputs *inputs, XButtons *out, uint16_t sticks[4], uint16_t triggers[4])
{
    memset(out, 0, sizeof(*out));
    memset(sticks, 0, 4 * sizeof(*sticks));
    memset(triggers, 0, 4 * sizeof(*triggers));

    const Controls *controls = &inputs->controls;
    const MappedControls *mapped = &controls->mapped;
    /* The mapped buttons are numbered as in mapping/pad_keys.h. */
    uint32_t keys = mapped->buttons;
    XButtons buttons;
    memset(&buttons, 0, sizeof(buttons));
    buttons.up = keys >> PAD_DPAD_UP;
    buttons.down = keys >> PAD_DPAD_DOWN;
    buttons.left = keys >> PAD_DPAD_LEFT;
    buttons.right = keys >> PAD_DPAD_RIGHT;
    buttons.start = keys >> PAD_START;
    buttons.back = keys >> PAD_SELECT;
    buttons.ls = keys >> PAD_LS;
    buttons.rs = keys >> PAD_RS;
    buttons.lb = keys >> PAD_LB;
    buttons.rb = keys >> PAD_RB;
    buttons.a = keys >> PAD_A;
    buttons.b = keys >> PAD_B;
    buttons.x = keys >> PAD_X;
    buttons.y = keys >> PAD_Y;

    uint32_t raw = controls->buttons.mask;
    uint8_t guide = 0;
    if (settings()->global.xinput_home == 1 && !(raw & (1u << GP_MENU)))
        guide = (raw >> GP_HOME) & 1;
    buttons.guide = guide;
    out->bits = buttons.bits;
    out->extra = 0;
    pack_sticks(mapped, sticks);
    triggers[0] = mapped->lt;
    triggers[1] = mapped->rt;
}

static bool pressed(const Buttons *buttons, enum Button key)
{
    return (buttons->bytes[key / 8] & (1u << (key % 8))) != 0;
}

/* The radio forwards this EE 10 payload to the receiver. Mouse movement
 * starts at an odd offset, so copy the two signed deltas as bytes. */
typedef struct {
    uint8_t type, groups;
    uint16_t buttons, extra;
    uint8_t lt, rt;
    int16_t sticks[4];
    uint8_t mouse_buttons, motion[4];
    uint8_t modifiers, keys[3], consumer_keys;
    uint16_t system_keys;
} FullInput;

_Static_assert(sizeof(FullInput) == 28, "EE 10 payload size");
_Static_assert(offsetof(FullInput, sticks) == 8, "XInput stick axes");
_Static_assert(offsetof(FullInput, motion) == 17, "mouse deltas");
_Static_assert(offsetof(FullInput, modifiers) == 21, "keyboard");
_Static_assert(offsetof(FullInput, consumer_keys) == 25, "consumer control");
_Static_assert(offsetof(FullInput, system_keys) == 26, "system control");

bool build_xinput(uint8_t *frame, const Inputs *inputs)
{
    if (!frame || !inputs)
        return false;
    if (!inputs->controls.mapped.valid)
        return false;
    XButtons buttons;
    uint16_t sticks[4], triggers[4];
    convert_xinput(inputs, &buttons, sticks, triggers);

    const Controls *controls = &inputs->controls;
    const KeyboardMouse *kb = &controls->keyboard;
    FullInput report = {0};
    report.type = INPUT_FULL;
    report.groups = GROUP_GAMEPAD | (kb->flags & GROUP_DESKTOP);
    report.buttons = buttons.bits;

    /* M1-M6, Menu and Mode occupy the low byte. The wheel uses the high byte. */
    uint32_t extra = 0;
    if (pressed(&controls->buttons, GP_M1))
        extra |= 1;
    if (pressed(&controls->buttons, GP_M2))
        extra |= 2;
    if (pressed(&controls->buttons, GP_M3))
        extra |= 4;
    if (pressed(&controls->buttons, GP_M4))
        extra |= 8;
    if (pressed(&controls->buttons, GP_M5))
        extra |= 16;
    if (pressed(&controls->buttons, GP_M6))
        extra |= 32;
    if (pressed(&controls->buttons, GP_MENU))
        extra |= 64;
    if (pressed(&controls->buttons, GP_MODE))
        extra |= 128;
    report.extra = extra;
    report.lt = triggers[0];
    report.rt = triggers[1];

    /* This frame carries the original X/Y order of the mapped sticks. */
    report.sticks[0] = controls->mapped.sticks[0];
    report.sticks[1] = controls->mapped.sticks[1];
    report.sticks[2] = controls->mapped.sticks[2];
    report.sticks[3] = controls->mapped.sticks[3];

    if (kb->flags & MOUSE) {
        report.mouse_buttons = kb->mouse_buttons;
        extra |= (uint8_t)kb->wheel << 8;
        report.extra = extra;
        int16_t move[] = {kb->dx, kb->dy};
        memcpy(report.motion, move, sizeof report.motion);
        if (kb->mouse_buttons && !(move[0] | move[1]))
            memset(report.sticks, 0, sizeof report.sticks);
    }
    if (kb->flags & KEYBOARD) {
        report.modifiers = kb->modifiers;
        report.keys[0] = kb->keys[0];
        report.keys[1] = kb->keys[1];
        report.keys[2] = kb->keys[2];
    }
    if (kb->flags & CONSUMER_CONTROL)
        report.consumer_keys = kb->consumer_keys;
    if (kb->flags & SYSTEM_CONTROL)
        report.system_keys = kb->system_keys;

    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, CMD_INPUT);
    memcpy(frame + 3, &report, sizeof(report));
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
    return true;
}

/* The whole CMD_DINPUT frame. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2], command;
    int16_t sticks[STICK_AXES];
    uint8_t buttons[4]; /* Buttons.bytes */
    uint8_t lt, rt;
    int16_t gyro[3], accel[3];
    uint8_t unused;
    uint8_t flags; /* DINPUT_ bits */
    uint8_t checksum;
} DInputFrame;

_Static_assert(sizeof(DInputFrame) == REPORT_SIZE, "DInput frame");
_Static_assert(offsetof(DInputFrame, gyro) == 17 && offsetof(DInputFrame, flags) == 30,
               "DInput fields");

enum { DINPUT_RAW_AXES = 1, DINPUT_RT_DIGITAL = 2, DINPUT_LT_DIGITAL = 4 };

/* A trigger is also a button once its travel is past this. */
enum { DINPUT_TRIGGER_TRAVEL = 64 };

bool build_dinput(uint8_t *frame, const Inputs *inputs)
{
    if (!frame || !inputs)
        return false;
    const Controls *controls = &inputs->controls;
    const RawSample *sample = &inputs->raw;
    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, CMD_DINPUT);
    DInputFrame *report = (DInputFrame *)frame;

    if (factory_raw_axes()) {
        report->sticks[AXIS_LX] = (int16_t)sample->axes.lx;
        report->sticks[AXIS_LY] = (int16_t)sample->axes.ly;
        report->sticks[AXIS_RX] = (int16_t)sample->axes.rx;
        report->sticks[AXIS_RY] = (int16_t)sample->axes.ry;
        report->flags |= DINPUT_RAW_AXES;
    } else {
        memcpy(report->sticks, controls->sticks, sizeof report->sticks);
    }

    Buttons buttons = controls->buttons;
    if (controls->lt > DINPUT_TRIGGER_TRAVEL)
        buttons.lt = 1;
    if (controls->rt > DINPUT_TRIGGER_TRAVEL)
        buttons.rt = 1;
    memcpy(report->buttons, buttons.bytes, sizeof report->buttons);
    report->lt = controls->lt;
    report->rt = controls->rt;
    if (!controls->lt_analog)
        report->flags |= DINPUT_LT_DIGITAL;
    if (!controls->rt_analog)
        report->flags |= DINPUT_RT_DIGITAL;

    memcpy(report->gyro, sample->gyro, sizeof report->gyro);
    memcpy(report->accel, sample->accel, sizeof report->accel);
    finish_frame(frame);
    return true;
}
