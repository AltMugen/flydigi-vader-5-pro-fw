#include "system/transitions.h"
#include "display/board_output.h"
#include "display/indication.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "driver/pwm.h"
#include "haptics/pulse.h"
#include "protocol/output.h"
#include "protocol/rumble.h"
#include "protocol/transport.h"
#include "system/status.h"

/* The steps of a change of state. The old state's leave runs first, then the
 * new state's prepare, start and finish. A prepare or start step returns
 * false to refuse the change. */
typedef struct {
    bool (*prepare)(const DeviceStatus *s);
    bool (*start)(const DeviceStatus *s);
    void (*leave)(const DeviceStatus *s);
    void (*finish)(const DeviceStatus *s);
} Transition;

void silence_outputs(void)
{
    clear_output();
    play_pulse((Pulse){.type = PULSE_CANCEL});
}

static bool is_wired(uint8_t mode, uint8_t transport)
{
    switch (mode) {
        case CONNECTION_DONGLE:
        case CONNECTION_DONGLE_ALIAS:
            return true;
        case CONNECTION_BLUETOOTH:
        case CONNECTION_BLUETOOTH_ALIAS:
            return transport == TRANSPORT_CABLE;
        default:
            return false;
    }
}

static OutputMode link_output(uint8_t mode, uint8_t transport)
{
    if (transport == TRANSPORT_INJECTED)
        return OUTPUT_OFF;
    switch (mode) {
        case CONNECTION_BLUETOOTH:
            if (transport == TRANSPORT_CABLE)
                return OUTPUT_WIRED;
            return OUTPUT_BLUETOOTH;
        case CONNECTION_BLUETOOTH_ALIAS:
            if (transport == TRANSPORT_CABLE)
                return OUTPUT_WIRED;
            return OUTPUT_BLUETOOTH_ALIAS;
        case CONNECTION_SWITCH:
            return OUTPUT_SWITCH;
        case CONNECTION_FLASHPLAY:
            return OUTPUT_FLASHPLAY;
        default:
            return OUTPUT_WIRED;
    }
}

static inline void configure_link(const DeviceStatus *s)
{
    if (is_wired(s->mode, s->transport))
        route_wired();
    else
        route_wireless();
    select_output(link_output(s->mode, s->transport));
}

static bool prepare_boot(const DeviceStatus *s)
{
    set_board_power(0);
    set_pin_mode(PIN_STATE_ACTIVE);
    pwm_stop_grips();
    return true;
}

static bool start_boot(const DeviceStatus *s)
{
    transport_init();
    route_wireless();
    select_output(OUTPUT_OFF);
    return true;
}

static bool start_factory(const DeviceStatus *s)
{
    route_wired();
    select_output(OUTPUT_WIRED);
    transport_init();
    return true;
}

static bool start_run(const DeviceStatus *s)
{
    configure_link(s);
    transport_init();
    return true;
}

static bool start_io(const DeviceStatus *s)
{
    configure_link(s);
    return true;
}

static void leave_run(const DeviceStatus *s)
{
    transport_init();
    route_wireless();
    if (s->power == DEVICE_STANDBY)
        return;
    select_output(OUTPUT_OFF);
}

static void leave_io(const DeviceStatus *s)
{
    if (s->power == DEVICE_STANDBY)
        return;
    select_output(OUTPUT_OFF);
}

static void finish_silent(const DeviceStatus *s)
{
    silence_outputs();
}

static void finish_run(const DeviceStatus *s)
{
    post_link_ready();
}

/* A step left out is one the state does not need: nothing is called, and a
 * missing check passes. */
static const Transition transitions[STATE_COUNT] = {
    [STATE_BOOT] = {.prepare = prepare_boot, .start = start_boot, .finish = finish_silent},
    [STATE_FACTORY] = {.start = start_factory, .finish = finish_silent},
    [STATE_SEQUENCE] = {.finish = finish_silent},
    [STATE_SLEEP] = {.finish = finish_silent},
    [STATE_READY] = {.finish = finish_silent},
    [STATE_RUN] = {.start = start_run, .leave = leave_run, .finish = finish_run},
    [STATE_RUN_WIRELESS] = {.start = start_run, .leave = leave_run, .finish = finish_run},
    [STATE_COMPANION] = {.start = start_io, .leave = leave_io, .finish = finish_run},
    [STATE_RAW] = {.start = start_io, .leave = leave_io, .finish = finish_run},
};

bool transition(RunState from, RunState to)
{
    if (!to || to >= STATE_COUNT || from >= STATE_COUNT)
        return false;
    if (from == to)
        return true;

    const Transition *old = from != STATE_NONE ? &transitions[from] : 0;
    const DeviceStatus *s = device_status();
    if (old && old->leave)
        old->leave(s);
    const Transition *next = &transitions[to];
    if (next->prepare && !next->prepare(s))
        return false;
    if (next->start && !next->start(s))
        return false;
    if (next->finish)
        next->finish(s);
    return true;
}
