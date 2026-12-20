#include "indication.h"
#include "lighting/animation.h"
#include "display.h"
#include "driver/delay.h"
#include "protocol/dock.h"
#include "protocol/wake.h"
#include "lighting/record.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

/* What the lights stand for. Also kept in DeviceStatus.extra. */
typedef enum {
    IND_IDLE,
    IND_DOCK_CONNECTED,
    IND_CHARGING,
    IND_CHARGING_LOW,
    IND_DOCK_CHARGING,
    IND_DOCK_LIGHTS,
    IND_UNSET
} IndicationMode;

/* What send_indication() is given. */
typedef enum {
    CODE_CONNECTED = 5,
    CODE_DISCONNECTED = 6,
    CODE_LINK_READY = 11,
    CODE_LINK = 12,
    CODE_SCAN = 24,
    CODE_PAIRING = 25
} IndicationCode;

typedef enum { OVERRIDE_NONE, OVERRIDE_SET, OVERRIDE_CLEAR } OverrideCommand;

enum {
    DOCK_DEBOUNCE_MS = 2000,   /* a dock that just appeared shows as idle this long */
    TRANSITION_MS = 1600,      /* how long indicate_now() shows the transition */
    TRANSITION_LOCK_MS = 4000, /* how long transition_busy() holds after indicate_now() */
    REFRESH_PASSES = 3,        /* written to status.refresh; only zero or not is read */
    REFRESH_DELAY = 2          /* passes of indication_update() before the colours go out */
};

static const uint8_t display_for_mode[IND_UNSET] = {
    [IND_IDLE] = DISPLAY_IDLE,          [IND_DOCK_CONNECTED] = DISPLAY_OFF,
    [IND_CHARGING] = DISPLAY_PROFILE,   [IND_CHARGING_LOW] = DISPLAY_PROFILE,
    [IND_DOCK_CHARGING] = DISPLAY_DOCK, [IND_DOCK_LIGHTS] = DISPLAY_DOCK,
};

typedef struct {
    uint8_t active, connected, second, first;
    uint16_t debounce;
} DockState;

static struct {
    DockState dock;
    uint8_t mode, charging; /* Charging here tracks the dock only. */
    uint8_t frame[36];
    uint8_t test;
    Color colors[LED_COUNT];
    uint8_t refresh;
    uint8_t transition, pending, locked, calibration, reserved, muted;
    uint8_t override, command, requested;
    uint8_t reload, loaded;
    uint16_t defer, duration;
    uint32_t until, sequence, deadline;
} status;

static int profile_active(const DeviceStatus *state)
{
    if (!state->active && state->charging)
        return 0;
    return state->link == LINK_CONNECTED || (on_dongle(state->mode) && !state->transport);
}

static int dock_lights(uint8_t mode)
{
    return mode == IND_DOCK_CHARGING || mode == IND_DOCK_LIGHTS;
}

/* Return true when the caller still has to issue the pairing indication. */
static _Bool scan_unless_pairing(uint8_t started)
{
    if (!started) {
        indicate_scan();
        return 0;
    }
    return 1;
}

static void indicate_charging(uint8_t started)
{
    if (scan_unless_pairing(started))
        indicate_pairing();
}

static void remember_mode(uint8_t charging, uint8_t mode)
{
    status.mode = mode;
    status.charging = charging;
}

static int notify_mode(uint8_t mode, uint8_t started)
{
    switch (mode) {
        case IND_DOCK_CONNECTED:
        case IND_DOCK_LIGHTS:
            indicate_charging(started);
            indicate_connected();
            return 0;
        case IND_CHARGING:
        case IND_CHARGING_LOW:
        case IND_DOCK_CHARGING:
            return scan_unless_pairing(started);
        default:
            indicate_charging(started);
            indicate_disconnected();
            return 0;
    }
}

static void set_indication(uint8_t charging, uint8_t mode)
{
    if (status.mode == mode && status.charging == charging)
        return;

    uint8_t started = status.charging != charging && charging;
    status_extra(mode);

    if (notify_mode(mode, started)) {
        indicate_pairing();
        remember_mode(charging, mode);
        return;
    }
    remember_mode(charging, mode);
}

static void update_animation(void)
{
    const DeviceStatus *state = device_status();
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
    status.mode = IND_UNSET;
}

void indicate_scan(void)
{
    send_indication(CODE_SCAN);
}

void indicate_pairing(void)
{
    status.refresh = REFRESH_PASSES;
    status.defer = REFRESH_DELAY;
    send_indication(CODE_PAIRING);
}

void indicate_disconnected(void)
{
    send_indication(CODE_DISCONNECTED);
}

void indicate_connected(void)
{
    send_indication(CODE_CONNECTED);
}

void post_link_ready(void)
{
    status.reload = 1;
    send_indication(CODE_LINK_READY);
}

void indicate_link(void)
{
    send_indication(CODE_LINK);
}

void refresh_indication(void)
{
    status.refresh = REFRESH_PASSES;
    status.defer = REFRESH_DELAY;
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
    status.deadline = now + TRANSITION_LOCK_MS;
    status.transition = 0;
    status.pending = 1;
    status.duration = TRANSITION_MS;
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
    if (mode > DISPLAY_CALIBRATION || mode == DISPLAY_IDLE)
        return;
    status.requested = mode;
    status.command = OVERRIDE_SET;
}

void clear_indication(void)
{
    status.command = OVERRIDE_CLEAR;
}

static void test_rgb(uint8_t color, uint8_t *red, uint8_t *green, uint8_t *blue)
{
    switch (color) {
        default:
            *red = 0;
            *green = 0;
            *blue = 0;
            return;
        case 1:
            *red = 0;
            *green = 255;
            *blue = 0;
            return;
        case 2:
            *red = 255;
            *green = 0;
            *blue = 0;
            return;
        case 3:
            *red = 0;
            *green = 0;
            *blue = 255;
            return;
        case 4:
            *red = 255;
            *green = 255;
            *blue = 255;
            return;
    }
}

void test_color(uint8_t color)
{
    uint8_t red, blue, green;
    test_rgb(color, &red, &green, &blue);
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        status.colors[i].red = red;
        status.colors[i].green = green;
        status.colors[i].blue = blue;
    }
    status.test = 1;
}

static _Bool clear_detached_dock(DockState *dock, uint8_t active)
{
    _Bool removed = 0;

    if (dock->active) {
        if (active)
            return 0;
        dock->debounce = 0;
        dock->active = 0;
        dock->connected = 0;
        dock->second = 0;
        dock->first = 0;
        removed = 1;
    }
    return removed;
}

static void read_dock_events(void)
{
    DockState *dock = &status.dock;
    while (dock_active()) {
        uint8_t type, size, data[sizeof status.frame];
        if (!next_dock_event(&type, data, sizeof data, &size))
            break;
        if (type == DOCK_LIGHTS) {
            memcpy(status.frame, data, size < sizeof data ? size : sizeof data);
            if (dock_lights(status.mode)) {
                status.refresh = REFRESH_PASSES;
                status.defer = REFRESH_DELAY;
            }
            indication_available(status.frame);
        } else if (type == DOCK_CONNECTION && size >= 4) {
            uint8_t active = data[0], first = data[1];
            uint8_t second = data[2], connected = data[3];

            if (!dock->active && active) {
                dock->debounce = DOCK_DEBOUNCE_MS;
            } else if (clear_detached_dock(dock, active)) {
                continue;
            }
            if (active) {
                dock->active = active;
                dock->connected = connected;
                dock->second = second;
                dock->first = first;
            }
        }
    }
}

static void show_charging(int docked, uint8_t charging)
{
    const DockState *dock = &status.dock;

    if (docked > 0) {
        if (dock->connected)
            set_indication(1, IND_DOCK_CONNECTED);
        else if (dock->first || dock->second)
            set_indication(1, IND_DOCK_CHARGING);
        else
            set_indication(1, IND_CHARGING);
    } else if (charging && device_status()->transport) {
        set_indication(0, IND_CHARGING_LOW);
    } else {
        set_indication(0, IND_CHARGING);
    }
}

static uint8_t update_charging(uint8_t active, uint8_t charging)
{
    uint8_t result = UINT8_MAX;

    if (active) {
        show_charging(status.dock.active, charging);
        result = 0;
    }
    return result;
}

static void update_dock(void)
{
    const DockState *dock = &status.dock;
    uint8_t active = device_status()->active;
    uint8_t charging = device_status()->charging;

    if (update_charging(active, charging) == 0)
        return;

    if (dock->active && dock->connected) {
        set_indication(0, IND_DOCK_CONNECTED);
    } else if (dock->active && (dock->first || dock->second)) {
        set_indication(0, IND_DOCK_LIGHTS);
    } else if (charging) {
        set_indication(0, IND_IDLE);
    }
}

static void update_display(void)
{
    const DeviceStatus *state = device_status();
    uint8_t mode = status.mode;

    if (status.muted) {
        force_display(DISPLAY_OFF);
        return;
    }
    if (status.override) {
        force_display(status.requested);
        return;
    }
    if (status.calibration || status.reserved) {
        set_display(DISPLAY_CALIBRATION);
        return;
    }

    if (status.pending) {
        if (!display_ready(DISPLAY_TRANSITION, status.sequence)) {
            force_display(DISPLAY_TRANSITION);
            return;
        }
        status.transition = 1;
        status.pending = 0;
        status.until = ticks() + status.duration;
    }
    if (status.transition) {
        if ((int32_t)(ticks() - status.until) < 0) {
            force_display(DISPLAY_TRANSITION);
            return;
        }
        status.transition = 0;
        status.locked = 0;
    }

    if (mode == IND_DOCK_CONNECTED) {
        set_display(DISPLAY_OFF);
        return;
    }
    if (dock_lights(mode)) {
        set_display(DISPLAY_DOCK);
        return;
    }
    if (profile_active(state)) {
        status.transition = 0;
        set_display(DISPLAY_PROFILE);
    } else {
        if (mode == IND_UNSET)
            mode = state->extra;
        set_display(mode < IND_UNSET ? display_for_mode[mode] : DISPLAY_PROFILE);
    }
}

static void send_test_colors(void)
{
    if (!status.test)
        return;
    status.test = 0;
    send_colors(status.colors, sizeof status.colors);
}

static void apply_override(void)
{
    switch (status.command) {
        case OVERRIDE_SET:
            status.override = 1;
            break;
        case OVERRIDE_CLEAR:
            status.override = 0;
            status.requested = DISPLAY_PROFILE;
            break;
        default:
            break;
    }
    status.command = OVERRIDE_NONE;
}

static DockState *pending_connection(int remaining)
{
    if (remaining <= 0)
        return NULL;
    return &status.dock;
}

static int frame_delay(void)
{
    return status.refresh ? status.defer : -1;
}

static void refresh_dock_colors(void)
{
    int delay = frame_delay();

    if (delay < 0)
        return;
    if (delay) {
        status.defer = delay - 1;
    } else {
        /* The controller takes the last ten colors of the 12-LED frame. */
        send_colors(status.frame + 2 * sizeof(Color), sizeof status.colors);
        status.refresh = 0;
        status.defer = 0;
    }
}

void indication_update(uint16_t elapsed)
{
    send_test_colors();
    apply_override();

    read_dock_events();

    /* Reevaluate the dock one tick after the debounce timer runs out. */
    DockState *dock = &status.dock;
    DockState *waiting = pending_connection(dock->active ? dock->debounce : 0);
    if (waiting && !waiting->connected) {
        if (elapsed >= waiting->debounce)
            waiting->debounce = 0;
        else
            waiting->debounce -= elapsed;
        set_indication(0, IND_IDLE);
    } else {
        update_dock();
    }

    refresh_dock_colors();
    update_animation();
    update_display();
}
