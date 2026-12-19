#include "signals.h"
#include "command.h"
#include "keyboard.h"
#include "transport.h"
#include <stddef.h>

static uint8_t pairing, connected, menu_home, factory;
static uint8_t result, calibration_error, coverage, centered, gyro_calibrated;

void signal_pairing(void)
{
    pairing = 1;
}

void signal_connected(void)
{
    connected = 1;
}

void signal_menu_home(void)
{
    menu_home = 1;
}

void signal_factory_result(uint8_t status, uint8_t error, uint8_t covered,
                           uint8_t centered_axes, uint8_t gyro_ready)
{
    result = status;
    calibration_error = error;
    coverage = covered;
    centered = centered_axes;
    gyro_calibrated = gyro_ready;
    factory = 1;
}

void signal_reset(uint8_t mask)
{
}

void process_signals(void)
{
    if (pairing) {
        pairing = 0;
        start_companion_pairing();
    }
    if (connected) {
        connected = 0;
        set_companion_resolution();
    }
    if (menu_home) {
        menu_home = 0;
        start_website_shortcut();
    }
    if (factory) {
        uint8_t frame[REPORT_SIZE];
        uint8_t data[] = {2, 2, calibration_error, 1, coverage, centered, gyro_calibrated};
        factory = 0;
        build_reply(0xfa, result, result ? NULL : data, result ? 0 : sizeof(data), frame);
        post_frame(0, frame, 1);
    }
}
