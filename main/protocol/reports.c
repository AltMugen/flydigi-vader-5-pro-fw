#include "reports.h"
#include "command.h"
#include "companion.h"
#include "factory.h"
#include "input/buttons.h"
#include "mapping/keys.h"
#include "system/settings.h"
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
    /* The mapped buttons are numbered as in mapping/keys.h. */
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

static int pressed(const Buttons *buttons, enum Button key)
{
    return (int)(buttons->bytes[key / 8] & (1u << (key % 8)));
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

uint8_t build_xinput(uint8_t *frame, const Inputs *inputs)
{
    if (!frame || !inputs)
        return 0;
    if (!inputs->controls.mapped.valid)
        return 0;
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
    return 1;
}

static void put_sample(uint8_t *out, const int16_t *value)
{
    out[0] = *value;
    out[1] = (uint16_t)*value >> 8;
}

uint8_t build_dinput(uint8_t *frame, const Inputs *inputs)
{
    if (!frame || !inputs)
        return 0;
    const Controls *controls = &inputs->controls;
    uint8_t raw = raw_axes_enabled();
    int16_t lx = (int16_t)(raw ? inputs->axes.lx : controls->sticks[0]);
    int16_t ly = (int16_t)(raw ? inputs->axes.ly : controls->sticks[1]);
    int16_t rx = (int16_t)(raw ? inputs->axes.rx : controls->sticks[2]);
    int16_t ry = (int16_t)(raw ? inputs->axes.ry : controls->sticks[3]);
    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, CMD_DINPUT);
    frame[3] = lx;
    frame[4] = (uint16_t)lx >> 8;
    frame[5] = ly;
    frame[6] = (uint16_t)ly >> 8;
    frame[7] = rx;
    frame[8] = (uint16_t)rx >> 8;
    frame[9] = ry;
    frame[10] = (uint16_t)ry >> 8;
    frame[11] = controls->buttons.bytes[0];
    frame[12] = controls->buttons.bytes[1];
    frame[13] = controls->buttons.bytes[2];
    frame[14] = controls->buttons.bytes[3];
    frame[15] = controls->lt;
    frame[16] = controls->rt;
    if (controls->lt > 64)
        frame[12] |= 0x10;
    if (controls->rt > 64)
        frame[12] |= 0x20;
    put_sample(frame + 17, &inputs->gyro[0]);
    put_sample(frame + 19, &inputs->gyro[1]);
    put_sample(frame + 21, &inputs->gyro[2]);
    put_sample(frame + 23, &inputs->accel[0]);
    put_sample(frame + 25, &inputs->accel[1]);
    put_sample(frame + 27, &inputs->accel[2]);
    uint8_t flags = raw ? 1 : 0;
    if (!inputs->right_analog)
        flags |= 2;
    if (!inputs->left_analog)
        flags |= 4;
    frame[30] = flags;
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
    return 1;
}
