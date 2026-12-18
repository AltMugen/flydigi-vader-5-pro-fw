#include "reports.h"
#include "command.h"
#include "companion.h"
#include "factory.h"
#include "keyboard.h"
#include "input/buttons.h"
#include "system/settings.h"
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
    uint32_t keys = mapped->buttons;
    XButtons buttons;
    memset(&buttons, 0, sizeof(buttons));
    buttons.up = keys >> 10;
    buttons.down = keys >> 11;
    buttons.left = keys >> 12;
    buttons.right = keys >> 13;
    buttons.start = keys >> 7;
    buttons.back = keys >> 6;
    buttons.ls = keys >> 8;
    buttons.rs = keys >> 9;
    buttons.lb = keys >> 4;
    buttons.rb = keys >> 5;
    buttons.a = keys;
    buttons.b = keys >> 1;
    buttons.x = keys >> 2;
    buttons.y = keys >> 3;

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
    return buttons->bytes[key / 8] & (1u << (key % 8));
}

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
    uint8_t report[28] = {0};
    report[0] = 0x10;
    report[1] = 1 | (kb->flags & KEYBOARD_MOUSE_MASK);
    memcpy(report + 2, &buttons.bits, 2);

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
    memcpy(report + 4, &extra, 2);
    report[6] = triggers[0];
    report[7] = triggers[1];

    /* This frame carries the original X/Y order of the mapped sticks. */
    memcpy(report + 8, &controls->mapped.sticks[0], 2);
    memcpy(report + 10, &controls->mapped.sticks[1], 2);
    memcpy(report + 12, &controls->mapped.sticks[2], 2);
    memcpy(report + 14, &controls->mapped.sticks[3], 2);

    if (kb->flags & MOUSE) {
        report[16] = kb->mouse_buttons;
        extra |= (uint8_t)kb->wheel << 8;
        memcpy(report + 4, &extra, 2);
        int16_t move[] = {kb->dx, kb->dy};
        memcpy(report + 17, move, sizeof(move));
        if (kb->mouse_buttons && !(move[0] | move[1]))
            memset(report + 8, 0, 8);
    }
    if (kb->flags & KEYBOARD) {
        uint8_t keys[] = {kb->modifiers, kb->keys[0], kb->keys[1], kb->keys[2]};
        memcpy(report + 21, keys, sizeof(keys));
    }
    if (kb->flags & SYSTEM_CONTROL)
        report[25] = kb->system_key;
    if (kb->flags & CONSUMER_CONTROL)
        memcpy(report + 26, &kb->consumer_key, 2);

    memset(frame, 0, REPORT_SIZE);
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = COMPANION_COMMAND;
    memcpy(frame + 3, report, sizeof(report));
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
    int16_t lx = raw ? inputs->axes.lx : controls->sticks[0];
    int16_t ly = raw ? inputs->axes.ly : controls->sticks[1];
    int16_t rx = raw ? inputs->axes.rx : controls->sticks[2];
    int16_t ry = raw ? inputs->axes.ry : controls->sticks[3];
    memset(frame, 0, REPORT_SIZE);
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = COMPANION_ACK;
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
