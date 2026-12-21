#include "display/indication.h"
#include "base/clock.h"
#include "base/util.h"
#include "display/display.h"
#include "display/dock_state.h"
#include "display/link.h"
#include "display/policy.h"
#include "driver/optional_peripheral.h"
#include "lighting/animation.h"
#include "lighting/decode.h"
#include "profile/live_lighting.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

/* What send_indication() is given. */
typedef enum {
    CODE_CONNECTED = 5,
    CODE_DISCONNECTED = 6,
    CODE_LINK_READY = 11,
    CODE_LINK = 12,
    CODE_SCAN = 24,
    CODE_PAIRING = 25
} IndicationCode;

enum {
    TRANSITION_MS = 1600,      /* how long indicate_now() shows the transition */
    TRANSITION_LOCK_MS = 4000, /* how long transition_busy() holds after indicate_now() */
    REFRESH_PASSES = 3,        /* what a waiting refresh holds; only zero or not is read */
    REFRESH_DELAY = 2          /* passes of indication_update() before the colours go out */
};

static Indication indication;

/* Return true when the caller still has to issue the pairing indication. */
static bool scan_unless_pairing(bool started)
{
    if (!started) {
        indicate_scan();
        return false;
    }
    return true;
}

static void indicate_charging(bool started)
{
    if (scan_unless_pairing(started))
        indicate_pairing();
}

static void remember_mode(bool charging, IndicationMode mode)
{
    indication.mode = mode;
    indication.charging = charging;
}

/* Tell the peripheral about the new mode. True when the caller still has to
 * issue the pairing indication. */
static bool notify_mode(IndicationMode mode, bool started)
{
    switch (mode) {
        case IND_DOCK_CONNECTED:
        case IND_DOCK_LIGHTS:
            indicate_charging(started);
            indicate_connected();
            return false;
        case IND_CHARGING:
        case IND_CHARGING_LOW:
        case IND_DOCK_CHARGING:
            return scan_unless_pairing(started);
        default:
            indicate_charging(started);
            indicate_disconnected();
            return false;
    }
}

static void set_indication(bool charging, IndicationMode mode)
{
    if (indication.mode == mode && indication.charging == charging)
        return;

    bool started = indication.charging != charging && charging;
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
    IndicationMode mode = indication.mode;
    if (!policy_profile_active(state) || policy_dock_lights(mode) || indication.override.active ||
        indication.transition.active) {
        indication.animation.loaded = false;
        return;
    }
    if (!indication.animation.reload && indication.animation.loaded)
        return;
    indication.animation.reload = false;
    indication.animation.loaded = true;
    const uint8_t *data = lighting_data();
    uint16_t size = lighting_size();
    Animation animation;
    if (decode_lighting(data, size, &animation))
        send_animation(&animation, sizeof animation);
}

void indication_init(void)
{
    memset(&indication, 0, sizeof indication);
    indication.mode = IND_UNSET;
    dock_state_init();
}

void indicate_scan(void)
{
    send_indication(CODE_SCAN);
}

void indicate_pairing(void)
{
    indication.refresh.pending = REFRESH_PASSES;
    indication.refresh.defer = REFRESH_DELAY;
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
    indication.animation.reload = true;
    send_indication(CODE_LINK_READY);
}

void indicate_link(void)
{
    send_indication(CODE_LINK);
}

void refresh_indication(void)
{
    indication.refresh.pending = REFRESH_PASSES;
    indication.refresh.defer = REFRESH_DELAY;
    indication_available(dock_state()->frame);
}

void indicate_after(uint16_t delay)
{
    indication.transition.locked = false;
    indication.transition.active = false;
    indication.transition.pending = true;
    indication.transition.duration = delay ? delay : 1;
    indication.transition.sequence = start_display(DISPLAY_TRANSITION);
}

void indicate_now(void)
{
    uint32_t now = ticks();
    indication.transition.locked = true;
    indication.transition.deadline = now + TRANSITION_LOCK_MS;
    indication.transition.active = false;
    indication.transition.pending = true;
    indication.transition.duration = TRANSITION_MS;
    indication.transition.sequence = start_display(DISPLAY_TRANSITION);
}

bool transition_busy(void)
{
    return indication.transition.locked && (int32_t)(ticks() - indication.transition.deadline) < 0;
}

void indicate_calibration(bool active)
{
    indication.calibration = active;
}

void mute_output(bool muted)
{
    indication.muted = muted;
    if (muted)
        force_display(DISPLAY_OFF);
}

void override_indication(DisplayMode mode)
{
    if (mode > DISPLAY_CALIBRATION || mode == DISPLAY_IDLE)
        return;
    indication.override.requested = mode;
    indication.override.command = OVERRIDE_SET;
}

void clear_indication(void)
{
    indication.override.command = OVERRIDE_CLEAR;
}

/* The colours the factory test can ask for, by its colour number. Any other
 * number switches the lights off. */
static const Color test_colors[] = {
    {0, 0, 0},       /* off */
    {0, 255, 0},     /* green */
    {255, 0, 0},     /* red */
    {0, 0, 255},     /* blue */
    {255, 255, 255}, /* white */
};

void test_color(uint8_t color)
{
    Color shown = test_colors[color < ARRAY_SIZE(test_colors) ? color : 0];
    for (unsigned i = 0; i < LED_COUNT; ++i)
        indication.test.colors[i] = shown;
    indication.test.pending = true;
}

/* Take what the dock sent. Colours that arrive while its lights are shown
 * go to the board after the usual delay. */
static void read_dock_events(void)
{
    bool lights;
    while (dock_state_take_event(&lights)) {
        if (!lights)
            continue;
        if (policy_dock_lights(indication.mode)) {
            indication.refresh.pending = REFRESH_PASSES;
            indication.refresh.defer = REFRESH_DELAY;
        }
        indication_available(dock_state()->frame);
    }
}

static void update_dock(void)
{
    bool on_dock;
    IndicationMode mode = choose_indication(dock_state(), device_status(), &on_dock);

    if (mode != IND_UNSET)
        set_indication(on_dock, mode);
}

/* Count the transition down. True while the display has to show it. */
static bool advance_transition(void)
{
    if (indication.transition.pending) {
        if (!display_ready(DISPLAY_TRANSITION, indication.transition.sequence))
            return true;
        indication.transition.active = true;
        indication.transition.pending = false;
        indication.transition.until = ticks() + indication.transition.duration;
    }
    if (indication.transition.active) {
        if ((int32_t)(ticks() - indication.transition.until) < 0)
            return true;
        indication.transition.active = false;
        indication.transition.locked = false;
    }
    return false;
}

static void apply_display_choice(void)
{
    if (indication.muted) {
        force_display(DISPLAY_OFF);
        return;
    }
    if (indication.override.active) {
        force_display(indication.override.requested);
        return;
    }
    if (indication.calibration || indication.reserved) {
        set_display(DISPLAY_CALIBRATION);
        return;
    }
    if (advance_transition()) {
        force_display(DISPLAY_TRANSITION);
        return;
    }
    set_display(choose_display(indication.mode, device_status()));
}

static void send_test_colors(void)
{
    if (!indication.test.pending)
        return;
    indication.test.pending = false;
    send_colors(indication.test.colors, sizeof indication.test.colors);
}

static void apply_override(void)
{
    switch (indication.override.command) {
        case OVERRIDE_SET:
            indication.override.active = true;
            break;
        case OVERRIDE_CLEAR:
            indication.override.active = false;
            indication.override.requested = DISPLAY_PROFILE;
            break;
        default:
            break;
    }
    indication.override.command = OVERRIDE_NONE;
}

static int frame_delay(void)
{
    return indication.refresh.pending ? indication.refresh.defer : -1;
}

static void refresh_dock_colors(void)
{
    int delay = frame_delay();

    if (delay < 0)
        return;
    if (delay) {
        indication.refresh.defer = delay - 1;
    } else {
        /* The controller takes the last ten colors of the 12-LED frame. */
        send_colors(dock_state()->frame + 2 * sizeof(Color), LED_COUNT * sizeof(Color));
        indication.refresh.pending = 0;
        indication.refresh.defer = 0;
    }
}

void indication_update(uint16_t elapsed)
{
    send_test_colors();
    apply_override();

    read_dock_events();

    /* Reevaluate the dock one tick after the debounce timer runs out. */
    if (dock_state_debounce(elapsed))
        set_indication(false, IND_IDLE);
    else
        update_dock();

    refresh_dock_colors();
    update_animation();
    apply_display_choice();
}
