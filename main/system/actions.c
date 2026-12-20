#include "status.h"
#include "display/display.h"
#include "display/indication.h"
#include "protocol/output.h"
#include "protocol/transport.h"
#include "actions.h"
#include "driver/board.h"
#include "driver/pins.h"
#include "haptics/pulse.h"

int prepare_run(const DeviceStatus *s)
{
    return 1;
}

void leave_boot(const DeviceStatus *s) {}

void finish_run(const DeviceStatus *s)
{
    post_link_ready();
}

int start_boot(const DeviceStatus *s)
{
    transport_init();
    route_wireless();
    select_output(0);
    return 1;
}

int start_factory(const DeviceStatus *s)
{
    route_wired();
    select_output(5);
    transport_init();
    return 1;
}

int prepare_boot(const DeviceStatus *s)
{
    set_board_power(0);
    set_pin_mode(2);
    board_wake();
    return 1;
}

void leave_run(const DeviceStatus *s)
{
    transport_init();
    route_wireless();
    if (s->power == DEVICE_STANDBY)
        return;
    select_output(0);
}

void leave_ready(const DeviceStatus *s) {}

int prepare_ready(const DeviceStatus *s)
{
    return 1;
}

static int wired_mode(uint8_t mode, uint8_t transport)
{
    switch (mode) {
        case CONNECTION_DONGLE:
        case CONNECTION_DONGLE_ALIAS:
            return 1;
        case CONNECTION_BLUETOOTH:
        case CONNECTION_BLUETOOTH_ALIAS:
            return transport == TRANSPORT_CABLE;
        default:
            return 0;
    }
}

static uint8_t output_mode(uint8_t mode, uint8_t transport)
{
    if (transport == TRANSPORT_INJECTED)
        return 0;
    switch (mode) {
        case CONNECTION_BLUETOOTH:
            if (transport == TRANSPORT_CABLE)
                return 5;
            return 1;
        case CONNECTION_BLUETOOTH_ALIAS:
            if (transport == TRANSPORT_CABLE)
                return 5;
            return 2;
        case CONNECTION_SWITCH:
            return 3;
        case CONNECTION_FLASHPLAY:
            return 4;
        default:
            return 5;
    }
}

static inline void configure_link(const DeviceStatus *s)
{
    if (wired_mode(s->mode, s->transport))
        route_wired();
    else
        route_wireless();
    select_output(output_mode(s->mode, s->transport));
}

int start_run(const DeviceStatus *s)
{
    configure_link(s);
    transport_init();
    return 1;
}

int start_ready(const DeviceStatus *s)
{
    return 1;
}

int prepare_companion(const DeviceStatus *s)
{
    return 1;
}

int prepare_raw(const DeviceStatus *s)
{
    return 1;
}

int prepare_factory(const DeviceStatus *s)
{
    return 1;
}

int prepare_sequence(const DeviceStatus *s)
{
    return 1;
}

int start_sequence(const DeviceStatus *s)
{
    return 1;
}

int prepare_sleep(const DeviceStatus *s)
{
    return 1;
}

int start_sleep(const DeviceStatus *s)
{
    return 1;
}

void leave_sleep(const DeviceStatus *s) {}

void leave_sequence(const DeviceStatus *s) {}

void leave_factory(const DeviceStatus *s) {}

void finish_sleep(const DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void leave_io(const DeviceStatus *s)
{
    if (s->power == DEVICE_STANDBY)
        return;
    select_output(0);
}

void finish_factory(const DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_boot(const DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_sequence(const DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_ready(const DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

int start_io(const DeviceStatus *s)
{
    configure_link(s);
    return 1;
}
