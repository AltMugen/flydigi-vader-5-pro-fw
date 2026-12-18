#include "indication.h"
#include "animation.h"
#include "display.h"
#include "driver/delay.h"
#include "protocol/wake.h"
#include "storage/current.h"
#include "system/status.h"
#include <string.h>

typedef struct {
    uint8_t active, connected, second, first;
    uint16_t debounce;
} DockState;

static struct {
    DockState dock;
    uint8_t mode, charging;
    uint8_t frame[36];
    uint8_t test;
    Color colors[10];
    uint8_t refresh;
    uint8_t transition, pending, locked, calibration, reserved, muted;
    uint8_t override, command, requested;
    uint8_t reload, loaded;
    uint16_t defer, duration;
    uint32_t until, sequence, deadline;
} status;

static int profile_active(const LinkState *state)
{
    if (!state->charging && state->battery_low)
        return 0;
    return state->link == 1 ||
           ((state->mode == 1 || state->mode == 3) && !state->transport);
}

static int dock_lights(uint8_t mode)
{
    return mode == 4 || mode == 5;
}

void update_animation(void)
{
    const LinkState *state = link_state();
    uint8_t mode = status.mode;
    if (!profile_active(state) || dock_lights(mode) || status.override || status.transition) {
        status.loaded = 0;
        return;
    }
    if (!status.reload && status.loaded)
        return;
    status.reload = 0;
    status.loaded = 1;
    const uint8_t *data = lighting_data();
    uint16_t size = lighting_size();
    Animation animation;
    if (decode_lighting(data, size, &animation))
        send_animation(&animation, sizeof animation);
}

void indication_init(void)
{
    memset(&status, 0, sizeof status);
    status.mode = 6;
}

void indicate_scan(void)
{
    send_indication(24);
}

void indicate_pairing(void)
{
    status.refresh = 3;
    status.defer = 2;
    send_indication(25);
}

void indicate_disconnected(void)
{
    send_indication(6);
}

void indicate_connected(void)
{
    send_indication(5);
}

void post_link_ready(void)
{
    status.reload = 1;
    send_indication(11);
}

void indicate_link(void)
{
    send_indication(12);
}

void refresh_indication(void)
{
    status.refresh = 3;
    status.defer = 2;
    indication_available(status.frame);
}

void indicate_after(uint16_t delay)
{
    status.locked = 0;
    status.transition = 0;
    status.pending = 1;
    status.duration = delay ? delay : 1;
    status.sequence = start_display(DISPLAY_TRANSITION);
}

void indicate_now(void)
{
    uint32_t now = ticks();
    status.locked = 1;
    status.deadline = now + 4000;
    status.transition = 0;
    status.pending = 1;
    status.duration = 1600;
    status.sequence = start_display(DISPLAY_TRANSITION);
}

int transition_busy(void)
{
    return status.locked && (int32_t)(ticks() - status.deadline) < 0;
}

void indicate_calibration(uint8_t active)
{
    status.calibration = !!active;
}

static int set_muted(uint8_t muted)
{
    if (!muted) {
        status.muted = 0;
        return 0;
    }
    status.muted = 1;
    return 1;
}

void mute_output(uint8_t muted)
{
    if (set_muted(muted))
        force_display(DISPLAY_OFF);
}

void override_indication(uint8_t mode)
{
    if (mode > 5 || mode == 3)
        return;
    status.requested = mode;
    status.command = 1;
}

void clear_indication(void)
{
    status.command = 2;
}

static void test_rgb(uint8_t color, uint8_t *red, uint8_t *green, uint8_t *blue)
{
    switch (color) {
    default: *red =   0; *green =   0; *blue =   0; return;
    case 1: *red =   0; *green = 255; *blue =   0; return;
    case 2: *red = 255; *green =   0; *blue =   0; return;
    case 3: *red =   0; *green =   0; *blue = 255; return;
    case 4: *red = 255; *green = 255; *blue = 255; return;
    }
}

void test_color(uint8_t color)
{
    uint8_t red, blue, green;
    test_rgb(color, &red, &green, &blue);
    for (unsigned i = 0; i < 10; ++i) {
        status.colors[i].red = red;
        status.colors[i].green = green;
        status.colors[i].blue = blue;
    }
    status.test = 1;
}
