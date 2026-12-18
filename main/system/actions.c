#include "actions.h"
#include "haptics/pulse.h"

void report_start(void);
void report_stop(void);
void route_wired(void);
void route_wireless(void);
void select_output(uint8_t output);
void set_board_power(uint8_t enabled);
void set_pin_mode(uint8_t mode);
void board_wake(void);
void post_link_ready(void);
void clear_output(void);

int prepare_run(DeviceStatus *s)
{
    return 1;
}

void leave_boot(DeviceStatus *s)
{
}

void finish_run(DeviceStatus *s)
{
    post_link_ready();
}

int start_boot(DeviceStatus *s)
{
    report_stop();
    route_wireless();
    select_output(0);
    return 1;
}

int start_idle(DeviceStatus *s)
{
    route_wired();
    select_output(5);
    report_start();
    return 1;
}

int prepare_boot(DeviceStatus *s)
{
    set_board_power(0);
    set_pin_mode(2);
    board_wake();
    return 1;
}

void leave_run(DeviceStatus *s)
{
    report_stop();
    route_wireless();
    if (s->power == 1)
        return;
    select_output(0);
}

void leave_ready(DeviceStatus *s)
{
}

int prepare_ready(DeviceStatus *s)
{
    return 1;
}

static int wired_mode(uint8_t mode, uint8_t transport)
{
    switch (mode) {
    case 1:
    case 3:
        return 1;
    case 2:
    case 4:
        return !transport;
    default:
        return 0;
    }
}

static uint8_t output_mode(uint8_t mode, uint8_t transport)
{
    if (transport == 2)
        return 0;
    switch (mode) {
    case 2:
        if (transport == 0)
            return 5;
        return 1;
    case 4:
        if (transport == 0)
            return 5;
        return 2;
    case 5:
        return 3;
    case 6:
        return 4;
    default:
        return 5;
    }
}

static inline void configure_link(DeviceStatus *s)
{
    if (wired_mode(s->mode, s->transport))
        route_wired();
    else
        route_wireless();
    select_output(output_mode(s->mode, s->transport));
}

int start_run(DeviceStatus *s)
{
    configure_link(s);
    report_start();
    return 1;
}

int start_ready(DeviceStatus *s)
{
    return 1;
}

int prepare_usb(DeviceStatus *s)
{
    return 1;
}

int prepare_radio(DeviceStatus *s)
{
    return 1;
}

int prepare_idle(DeviceStatus *s)
{
    return 1;
}

int prepare_pair(DeviceStatus *s)
{
    return 1;
}

int start_pair(DeviceStatus *s)
{
    return 1;
}

int prepare_sleep(DeviceStatus *s)
{
    return 1;
}

int start_sleep(DeviceStatus *s)
{
    return 1;
}

void leave_sleep(DeviceStatus *s)
{
}

void leave_pair(DeviceStatus *s)
{
}

void leave_idle(DeviceStatus *s)
{
}

void finish_sleep(DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void leave_io(DeviceStatus *s)
{
    if (s->power == 1)
        return;
    select_output(0);
}

void finish_idle(DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_boot(DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_pair(DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

void finish_ready(DeviceStatus *s)
{
    clear_output();
    play_pulse((Pulse){.type = 1});
}

int start_io(DeviceStatus *s)
{
    configure_link(s);
    return 1;
}
