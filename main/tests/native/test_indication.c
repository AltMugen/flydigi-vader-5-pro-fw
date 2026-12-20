/* What display/indication.c tells the optional peripheral and the display
 * board on each pass: the indication for the power and dock state, the dock's
 * colours and the factory test's, the profile's animation, the host's
 * override, muting, calibration and the transition. The policy and the dock
 * state are the real ones; the rest is stood in for here and writes down what
 * it is asked. */
#include "display/indication.h"
#include "base/clock.h"
#include "display/display.h"
#include "display/dock_state.h"
#include "display/link.h"
#include "driver/optional_peripheral.h"
#include "lighting/decode.h"
#include "profile/live_lighting.h"
#include "protocol/dock.h"
#include "system/status.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* What the stand-ins were asked, one entry after another, each ended by
 * ';'. */
static char calls[2048];

static void note(const char *format, ...)
{
    size_t used = strlen(calls);
    va_list args;
    va_start(args, format);
    vsnprintf(calls + used, sizeof calls - used, format, args);
    va_end(args);
    used = strlen(calls);
    assert(used + 1 < sizeof calls);
    calls[used] = ';';
    calls[used + 1] = 0;
}

static DeviceStatus status;
static uint32_t now;
static uint32_t sequence;
static bool board_ready;
static bool decodes = true;
static const uint8_t lighting[] = {7, 7, 7};

/* Events the dock sends, taken in order. */
static struct {
    bool present;
    DockEventType type[8];
    uint8_t data[8][36], size[8];
    unsigned count, next;
} dock;

uint32_t ticks(void)
{
    return now;
}

const DeviceStatus *device_status(void)
{
    return &status;
}

void status_extra(uint8_t extra)
{
    status.extra = extra;
    note("extra %u", extra);
}

bool send_indication(uint8_t code)
{
    note("ind %u", code);
    return true;
}

bool indication_available(const void *frame)
{
    note("available %u", frame == dock_state()->frame);
    return true;
}

bool send_animation(const void *data, uint16_t length)
{
    note("animation %u", length);
    return true;
}

bool send_colors(const void *data, uint16_t length)
{
    const uint8_t *bytes = data;
    note("colors %u %02x%02x%02x", length, bytes[0], bytes[1], bytes[2]);
    return true;
}

uint32_t start_display(DisplayMode mode)
{
    note("start %u", mode);
    return ++sequence;
}

bool display_ready(DisplayMode mode, uint32_t before)
{
    assert(mode == DISPLAY_TRANSITION && before == sequence);
    return board_ready;
}

void force_display(DisplayMode mode)
{
    note("force %u", mode);
}

void set_display(DisplayMode mode)
{
    note("set %u", mode);
}

const uint8_t *lighting_data(void)
{
    return lighting;
}

uint16_t lighting_size(void)
{
    return sizeof lighting;
}

bool decode_lighting(const uint8_t *data, uint16_t size, Animation *out)
{
    assert(data == lighting && size == sizeof lighting);
    memset(out, 0, sizeof *out);
    note("decode");
    return decodes;
}

bool dock_active(void)
{
    return dock.present;
}

bool next_dock_event(DockEventType *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (dock.next == dock.count)
        return false;
    unsigned i = dock.next++;
    assert(dock.size[i] <= capacity);
    *type = dock.type[i];
    memcpy(data, dock.data[i], dock.size[i]);
    *length = dock.size[i];
    return true;
}

static void dock_event(DockEventType type, const uint8_t *data, uint8_t size)
{
    assert(dock.count < 8);
    dock.type[dock.count] = type;
    memcpy(dock.data[dock.count], data, size);
    dock.size[dock.count] = size;
    ++dock.count;
}

/* A controller switched on, with no link and no dock. */
static void start(void)
{
    memset(&status, 0, sizeof status);
    status.active = true;
    memset(&dock, 0, sizeof dock);
    now = 1000;
    board_ready = false;
    decodes = true;
    indication_init();
    calls[0] = 0;
}

/* What was asked for since the last check, which is forgotten. */
static void expect_calls(const char *expected)
{
    if (strcmp(calls, expected)) {
        printf("expected %s\n     got %s\n", expected, calls);
        assert(0);
    }
    calls[0] = 0;
}

/* One pass, and what it asked for. */
static void update(uint16_t elapsed, const char *expected)
{
    calls[0] = 0;
    indication_update(elapsed);
    expect_calls(expected);
}

static void check_codes(void)
{
    start();
    indicate_scan();
    indicate_pairing();
    indicate_disconnected();
    indicate_connected();
    post_link_ready();
    indicate_link();
    expect_calls("ind 24;ind 25;ind 6;ind 5;ind 11;ind 12;");
    puts("Indication codes passed");
}

/* With no dock the indication follows the power state, and is sent once
 * for each change. */
static void check_power(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");
    update(1, "set 2;");

    /* Charging on the wireless link while switched on. */
    status.charging = true;
    status.transport = TRANSPORT_WIRELESS;
    update(1, "extra 3;ind 24;set 2;");
    update(1, "set 2;");

    /* Charging while switched off: idle, which shows the scan and then the
     * disconnection. */
    status.active = false;
    update(1, "extra 0;ind 24;ind 6;set 3;");
    update(1, "set 3;");

    /* Switched off and not charging leaves the indication as it was. */
    status.charging = false;
    update(1, "set 3;");
    puts("Indications for the power state passed");
}

static void check_dock(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");

    /* A dock appears, holding nothing and connected to nothing: for 2 s it
     * shows as idle. */
    dock.present = true;
    dock_event(DOCK_CONNECTION, (const uint8_t[]){1, 0, 0, 0}, 4);
    update(1000, "extra 0;ind 24;ind 6;set 3;");
    update(999, "set 3;");
    update(1, "set 3;");

    /* Then it counts as charging on the dock, which brings up pairing and,
     * two passes later, the dock's colours. */
    update(1, "extra 2;ind 25;set 2;");
    update(1, "set 2;");
    update(1, "colors 30 000000;set 2;");
    update(1, "set 2;");

    /* Holding a device. */
    dock_event(DOCK_CONNECTION, (const uint8_t[]){1, 1, 0, 0}, 4);
    update(1, "extra 4;ind 24;set 4;");

    /* Colours from the dock while its lights are shown go out two passes
     * later, the last ten of its twelve. */
    uint8_t frame[36];
    for (unsigned i = 0; i < sizeof frame; ++i)
        frame[i] = i;
    dock_event(DOCK_LIGHTS, frame, sizeof frame);
    update(1, "available 1;set 4;");
    update(1, "set 4;");
    update(1, "colors 30 060708;set 4;");
    update(1, "set 4;");

    /* Connected to a host. */
    dock_event(DOCK_CONNECTION, (const uint8_t[]){1, 1, 0, 1}, 4);
    update(1, "extra 1;ind 24;ind 5;set 0;");

    /* Colours while the dock's lights are not shown are announced and not
     * sent. */
    dock_event(DOCK_LIGHTS, frame, sizeof frame);
    update(1, "available 1;set 0;");
    update(1, "set 0;");
    update(1, "set 0;");

    /* The dock goes. */
    dock_event(DOCK_CONNECTION, (const uint8_t[]){0, 0, 0, 0}, 4);
    update(1, "extra 2;ind 24;set 2;");
    puts("Indications on the dock passed");
}

/* refresh_indication() announces the dock's colours and sends them on the
 * third pass after. */
static void check_refresh(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");
    refresh_indication();
    expect_calls("available 1;");
    update(1, "set 2;");
    update(1, "set 2;");
    update(1, "colors 30 000000;set 2;");
    update(1, "set 2;");

    /* indicate_pairing() asks for the same. */
    indicate_pairing();
    expect_calls("ind 25;");
    update(1, "set 2;");
    update(1, "set 2;");
    update(1, "colors 30 000000;set 2;");
    puts("Dock colour refresh passed");
}

static void check_test_colors(void)
{
    static const char *const shown[] = {"000000", "00ff00", "ff0000", "0000ff", "ffffff"};
    for (unsigned color = 0; color < 256; ++color) {
        start();
        update(1, "extra 2;ind 24;set 2;");
        test_color(color);
        char expected[64];
        snprintf(expected, sizeof expected, "colors 30 %s;set 2;", shown[color < 5 ? color : 0]);
        update(1, expected);
        update(1, "set 2;");
    }
    puts("Test colours passed");
}

/* The profile's animation goes to the board once the profile's lights are
 * due, and again after the link came up. */
static void check_animation(void)
{
    start();
    status.link = LINK_CONNECTED;
    update(1, "extra 2;ind 24;decode;animation 320;set 2;");
    update(1, "set 2;");
    post_link_ready();
    expect_calls("ind 11;");
    update(1, "decode;animation 320;set 2;");
    update(1, "set 2;");

    /* One that does not decode is not sent, and not tried again. */
    decodes = false;
    post_link_ready();
    calls[0] = 0;
    update(1, "decode;set 2;");
    update(1, "set 2;");
    decodes = true;

    /* An override takes the animation away; it is sent when the override
     * ends. */
    override_indication(DISPLAY_DOCK);
    update(1, "force 4;");
    update(1, "force 4;");
    clear_indication();
    update(1, "decode;animation 320;set 2;");

    /* Without a link the profile's lights are not due. */
    status.link = LINK_SEARCHING;
    update(1, "set 2;");
    status.link = LINK_CONNECTED;
    update(1, "decode;animation 320;set 2;");

    /* On the dongle's cable they are. */
    start();
    status.mode = CONNECTION_DONGLE_ALIAS;
    status.transport = TRANSPORT_CABLE;
    update(1, "extra 2;ind 24;decode;animation 320;set 2;");
    puts("The profile's animation passed");
}

static void check_override(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");

    /* The idle display and any beyond calibration are not taken. */
    override_indication(DISPLAY_IDLE);
    override_indication(DISPLAY_CALIBRATION + 1);
    override_indication(255);
    update(1, "set 2;");

    for (unsigned mode = DISPLAY_OFF; mode <= DISPLAY_CALIBRATION; ++mode) {
        if (mode == DISPLAY_IDLE)
            continue;
        override_indication(mode);
        char expected[32];
        snprintf(expected, sizeof expected, "force %u;", mode);
        update(1, expected);
        update(1, expected);
    }

    /* The last request before a pass counts. */
    override_indication(DISPLAY_OFF);
    clear_indication();
    update(1, "set 2;");
    clear_indication();
    override_indication(DISPLAY_DOCK);
    update(1, "force 4;");
    clear_indication();
    update(1, "set 2;");
    puts("Display overrides passed");
}

/* Muting comes before everything, the override before calibration, and
 * calibration before the transition. */
static void check_precedence(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");
    indicate_calibration(true);
    update(1, "set 5;");
    override_indication(DISPLAY_PROFILE);
    update(1, "force 2;");
    mute_output(true);
    expect_calls("force 0;");
    update(1, "force 0;");
    mute_output(false);
    expect_calls("");
    update(1, "force 2;");
    clear_indication();
    update(1, "set 5;");
    indicate_after(10);
    expect_calls("start 1;");
    update(1, "set 5;");
    indicate_calibration(false);
    update(1, "force 1;");
    puts("Precedence of the displays passed");
}

static void check_transition(void)
{
    start();
    update(1, "extra 2;ind 24;set 2;");

    /* indicate_after(): shown for the given time once the board took it. */
    indicate_after(100);
    expect_calls("start 1;");
    assert(!transition_busy());
    update(1, "force 1;");
    now += 500;
    update(1, "force 1;");
    board_ready = true;
    update(1, "force 1;");
    now += 99;
    update(1, "force 1;");
    now += 1;
    update(1, "set 2;");
    update(1, "set 2;");

    /* No time at all is taken as 1 ms. */
    board_ready = false;
    indicate_after(0);
    expect_calls("start 1;");
    board_ready = true;
    update(1, "force 1;");
    now += 1;
    update(1, "set 2;");

    /* indicate_now(): 1600 ms, and busy until it ends or 4000 ms passed. */
    board_ready = false;
    indicate_now();
    expect_calls("start 1;");
    assert(transition_busy());
    now += 1000;
    update(1, "force 1;");
    assert(transition_busy());
    board_ready = true;
    update(1, "force 1;");
    now += 1599;
    update(1, "force 1;");
    assert(transition_busy());
    now += 1;
    update(1, "set 2;");
    assert(!transition_busy());

    /* A board that does not take it: busy up to the deadline, shown on. */
    board_ready = false;
    indicate_now();
    calls[0] = 0;
    now += 3999;
    assert(transition_busy());
    now += 1;
    assert(!transition_busy());
    update(1, "force 1;");

    /* indicate_after() takes the lock away. */
    indicate_now();
    assert(transition_busy());
    indicate_after(5);
    assert(!transition_busy());
    puts("The transition passed");
}

int main(void)
{
    check_codes();
    check_power();
    check_dock();
    check_refresh();
    check_test_colors();
    check_animation();
    check_override();
    check_precedence();
    check_transition();
    return 0;
}
