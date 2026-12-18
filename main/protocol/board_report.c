#include "companion.h"
#include "input/buttons.h"
#include "lighting/display.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

void show_pairing(void)
{
    request_pairing_display();
}

void companion_reports_init(void)
{
}

static void map_buttons(Buttons *buttons, uint32_t keys)
{
    buttons->up = keys >> 10;
    buttons->right = keys >> 13;
    buttons->down = keys >> 11;
    buttons->left = keys >> 12;
    buttons->a = keys;
    buttons->b = keys >> 1;
    buttons->select = keys >> 6;
    buttons->x = keys >> 2;
    buttons->y = keys >> 3;
    buttons->start = keys >> 7;
    buttons->lb = keys >> 4;
    buttons->rb = keys >> 5;
    buttons->ls = keys >> 8;
    buttons->rs = keys >> 9;
}

static void store_motion(uint8_t dest[6], const int16_t *x, const int16_t *y,
                         const int16_t *z)
{
    memcpy(dest, x, 2);
    memcpy(dest + 2, y, 2);
    memcpy(dest + 4, z, 2);
}

static bool swap_faces(Buttons *buttons, uint8_t mode)
{
    if (mode == 5) {
        const uint32_t faces = (1u << GP_A) | (1u << GP_B) | (1u << GP_X) | (1u << GP_Y);
        uint32_t swap = buttons->mask & faces;
        buttons->mask &= ~faces;
        buttons->mask |= ((swap << 1) & (1u << GP_B)) | ((swap >> 1) & (1u << GP_A))
                       | ((swap << 1) & (1u << GP_Y)) | ((swap >> 1) & (1u << GP_X));
        return true;
    }
    return false;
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
    out->percent = link_state()->percent;
    inputs->companion.output = *out;
    inputs->companion.output_ready = 1;
}

void companion_reports_update(Inputs *inputs)
{
    uint8_t mode = link_state()->mode;
    if (!inputs)
        return;
    const Controls *controls = &inputs->controls;
    const MappedControls *mapped = &controls->mapped;
    if (mode == 6) {
        if (!controls->axes_valid && !controls->buttons_valid)
            return;
    } else if (!mapped->valid) {
        return;
    }

    CompanionOutput out;
    memset(&out, 0, sizeof out);
    if (link_state()->flags) {
        memset(out.axes, 127, sizeof out.axes);
        queue_report(inputs, &out);
        return;
    }

    /* Raw reports flag any trigger travel. Mapped reports use the midpoint. */
    Buttons raw = controls->buttons;
    if (mode == 6) {
        Buttons buttons = raw;
        store_sticks(&out, controls->sticks);
        out.lt = controls->lt;
        buttons.lt = out.lt != 0;
        out.rt = controls->rt;
        buttons.rt = out.rt != 0;
        out.buttons[0] = buttons.bytes[0];
        out.buttons[1] = buttons.bytes[1];
        out.buttons[2] = buttons.bytes[2];
        out.buttons[3] = buttons.bytes[3];

        if (controls->imu_valid) {
            store_motion(out.gyro, &controls->gyro[0], &controls->gyro[1], &controls->gyro[2]);
            store_motion(out.accel, &controls->accel[0], &controls->accel[1], &controls->accel[2]);
        }
    } else {
        uint32_t keys = mapped->buttons;
        Buttons buttons = raw;
        map_buttons(&buttons, keys);
        if (link_state()->mode == 2 &&
            (settings()->global.xinput_home != 1 || (raw.mask & (1u << GP_MENU))))
            buttons.home = 0;
        swap_faces(&buttons, mode);
        store_sticks(&out, mapped->sticks);
        out.lt = mapped->lt;
        buttons.lt = out.lt >= 128;
        out.rt = mapped->rt;
        buttons.rt = out.rt >= 128;
        memcpy(out.buttons, buttons.bytes, sizeof out.buttons);

        if (controls->imu_valid) {
            int16_t z = -inputs->gyro[0];
            store_motion(out.gyro, &inputs->gyro[2], &inputs->gyro[1], &z);
            store_motion(out.accel, &inputs->accel[1], &inputs->accel[0], &inputs->accel[2]);
        }
    }
    queue_report(inputs, &out);

    while (display_event_pending()) {
        uint8_t type, length, data[4];
        if (!take_display_event(&type, data, sizeof data, &length))
            break;
    }
}
