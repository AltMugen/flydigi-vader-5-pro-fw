#include "display/board_output.h"
#include "base/clock.h"
#include "display/board_pairing.h"
#include "display/display.h"
#include "display/link.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "lighting/animation.h"
#include "protocol/board.h"
#include "system/device.h"
#include "system/pairing.h"
#include "system/status.h"
#include <string.h>

enum {
    POWER_OFF_MS = 500, /* the board stays off this long when the output changes */
    POWER_ON_MS = 300,  /* and gets this long before the first version request */
    OUTPUT_PROBES = 300,
    SHUTDOWN_SETTLE_MS = 4000,
    SHUTDOWN_INTERVAL_MS = 100,
    SHUTDOWN_RETRIES = 50
};

static BoardOutput output;

bool display_event_pending(void)
{
    return output.events.count != 0;
}

bool take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!output.events.count)
        return false;
    const DisplayEvent *event = &output.events.queue[output.events.head];
    *type = event->type;
    *length = event->length;
    if (data && capacity)
        memcpy(data, event->data, capacity < event->length ? capacity : event->length);
    output.events.head = (output.events.head + 1) % EVENT_CAPACITY;
    --output.events.count;
    return true;
}

OutputMode board_output_mode(void)
{
    return output.mode;
}

static bool select_board(uint8_t group, BoardAction action)
{
    const DeviceInfo *info = device_info();
    return board_select(group, action, &info->serial, sizeof info->serial);
}

static bool read_board_version(void)
{
    uint8_t version[2];
    bool ok = link_probe(version);
    if (ok)
        set_board_version(version);
    return ok;
}

static bool wants_pairing(const DeviceStatus *s, ConnectionMode mode)
{
    return s->mode == mode && mode_pairing(s->mode) == PAIR_REQUESTED;
}

static bool match_pairing(void)
{
    const DeviceStatus *s = device_status();
    switch (output.mode) {
        case OUTPUT_BLUETOOTH:
            return wants_pairing(s, CONNECTION_BLUETOOTH);
        case OUTPUT_SWITCH:
            return wants_pairing(s, CONNECTION_SWITCH);
        case OUTPUT_FLASHPLAY:
            return wants_pairing(s, CONNECTION_FLASHPLAY);
        default:
            return false;
    }
}

static inline void finish_output(OutputMode mode, uint8_t group)
{
    output.mode = mode;
    board_pairing_begin(mode != OUTPUT_WIRED);
    display_invalidate();
    if (match_pairing()) {
        select_board(group, BOARD_PAIR);
        board_pairing_wait();
    } else {
        select_board(group, BOARD_CONNECT);
    }
}

static void probe_output(OutputMode mode, uint8_t group, uint16_t attempts)
{
    for (uint16_t i = 0; i < attempts; ++i) {
        if (read_board_version()) {
            finish_output(mode, group);
            return;
        }
        delay_ms(PROBE_INTERVAL_MS);
    }
    /* A version timeout does not cancel the mode change. */
    finish_output(mode, group);
}

/* What the pins are set to before the board is switched on for an output. */
static const struct {
    RadioPower power_mode;
    PinState pin_mode;
} output_setup[] = {
    [OUTPUT_BLUETOOTH] = {RADIO_POWER_LOW_HIGH, PIN_STATE_IDLE},
    [OUTPUT_BLUETOOTH_ALIAS] = {RADIO_POWER_LOW_HIGH, PIN_STATE_IDLE},
    [OUTPUT_SWITCH] = {RADIO_POWER_LOW_HIGH, PIN_STATE_IDLE},
    [OUTPUT_FLASHPLAY] = {RADIO_POWER_LOW_LOW, PIN_STATE_IDLE},
    [OUTPUT_WIRED] = {RADIO_POWER_LOW_LOW, PIN_STATE_SLEEP},
    [OUTPUT_SHUTDOWN] = {RADIO_POWER_LOW_HIGH, PIN_STATE_IDLE}, /* leaves the pins as they are */
};

/* The group the board is told to select for an output other than OUTPUT_OFF. */
static uint8_t output_group(OutputMode mode)
{
    return strip_leds[mode - 1];
}

static void begin_shutdown(void)
{
    uint32_t now = ticks();
    output.shutdown.retries = SHUTDOWN_RETRIES;
    output.shutdown.start = now;
    output.shutdown.last_off = now;
    output.shutdown.last_version = now;
    output.shutdown.stage = SHUTDOWN_SETTLE;
}

static void reset_display(OutputMode mode)
{
    set_power_mode(output_setup[mode].power_mode);

    if (mode == OUTPUT_SHUTDOWN) {
        set_board_power(true);
        output.mode = mode;
        begin_shutdown();
        return;
    }

    set_board_power(false);
    delay_ms(POWER_OFF_MS);
    set_pin_mode(output_setup[mode].pin_mode);
    set_board_power(true);
    delay_ms(POWER_ON_MS);
    probe_output(mode, output_group(mode), OUTPUT_PROBES);
}

void select_output(OutputMode mode)
{
    if (mode > OUTPUT_SHUTDOWN)
        return;
    if (mode == OUTPUT_OFF) {
        board_pairing_stop();
        output.events.head = 0;
        output.events.tail = 0;
        output.events.count = 0;
        output.mode = OUTPUT_OFF;
        set_board_power(false);
        display_invalidate();
        return;
    }

    reset_display(mode);
}

/* Queue an event without data; a full queue drops it. */
static void push_event(uint8_t type)
{
    if (output.events.count >= EVENT_CAPACITY)
        return;
    output.events.queue[output.events.tail].type = type;
    output.events.queue[output.events.tail].length = 0;
    output.events.tail = (output.events.tail + 1) % EVENT_CAPACITY;
    ++output.events.count;
}

void poll_shutdown(void)
{
    if (output.shutdown.stage == SHUTDOWN_IDLE)
        return;
    if (output.shutdown.stage == SHUTDOWN_SETTLE) {
        if (ticks() - output.shutdown.start < SHUTDOWN_SETTLE_MS)
            return;
        output.shutdown.stage = SHUTDOWN_SWITCH_OFF;
    }
    if (output.shutdown.stage == SHUTDOWN_SWITCH_OFF) {
        uint32_t now = ticks();
        if (now - output.shutdown.last_off < SHUTDOWN_INTERVAL_MS)
            return;
        output.shutdown.last_off = now;
        if (output.shutdown.retries && !select_board(output_group(OUTPUT_SHUTDOWN), BOARD_OFF))
            --output.shutdown.retries;
        else
            output.shutdown.stage = SHUTDOWN_CONFIRM;
    } else {
        uint32_t now = ticks();
        if (now - output.shutdown.last_version < SHUTDOWN_INTERVAL_MS)
            return;
        output.shutdown.last_version = now;
        uint8_t version[2];
        if (link_probe(version)) {
            output.shutdown.stage = SHUTDOWN_IDLE;
            push_event(DISPLAY_EVENT_SHUTDOWN);
        }
    }
}
