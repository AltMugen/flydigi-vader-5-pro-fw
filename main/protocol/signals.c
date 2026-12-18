#include "signals.h"
#include "command.h"
#include "keyboard.h"
#include "legacy.h"
#include <stddef.h>

static uint8_t pairing, connected, menu_home, factory;
static uint8_t result, calibration_active, coverage, left, right;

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

void signal_factory_result(uint8_t status, uint8_t active, uint8_t covered,
                           uint8_t left_result, uint8_t right_result)
{
    result = status;
    calibration_active = active;
    coverage = covered;
    left = left_result;
    right = right_result;
    factory = 1;
}

void signal_reset(uint8_t mask)
{
}

void process_signals(void)
{
    if (pairing) {
        pairing = 0;
        query_companion();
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
        uint8_t data[] = {2, 2, calibration_active, 1, coverage, left, right};
        factory = 0;
        build_reply(0xfa, result, result ? NULL : data, result ? 0 : sizeof(data), frame);
        post_frame(0, frame, 1);
    }
}
