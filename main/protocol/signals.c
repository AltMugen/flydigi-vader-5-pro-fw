#include "protocol/signals.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/keyboard.h"
#include "protocol/transport.h"
#include "protocol/companion.h"
#include <stdbool.h>
#include <stddef.h>

/* What other modules asked the protocol to send. A signal_*() call raises a
 * flag; process_signals() sends what is raised in the protocol tick and
 * lowers it. */
static struct {
    bool pairing;
    bool connected;
    bool menu_home;
    bool factory;
    /* The outcome of the factory calibration, as signal_factory_result() got
     * it, kept until the frame goes out. */
    FactoryStatus result;
    uint8_t calibration_error, coverage, centered;
    bool gyro_calibrated;
} signals;

void signal_pairing(void)
{
    signals.pairing = true;
}

void signal_connected(void)
{
    signals.connected = true;
}

void signal_menu_home(void)
{
    signals.menu_home = true;
}

void signal_factory_result(FactoryStatus status, uint8_t error, uint8_t covered,
                           uint8_t centered_axes, bool gyro_ok)
{
    signals.result = status;
    signals.calibration_error = error;
    signals.coverage = covered;
    signals.centered = centered_axes;
    signals.gyro_calibrated = gyro_ok;
    signals.factory = true;
}

void process_signals(void)
{
    if (signals.pairing) {
        signals.pairing = false;
        send_pairing_request();
    }
    if (signals.connected) {
        signals.connected = false;
        send_resolution();
    }
    if (signals.menu_home) {
        signals.menu_home = false;
        start_website_shortcut();
    }
    if (signals.factory) {
        uint8_t frame[REPORT_SIZE];
        uint8_t data[] = {2,
                          2,
                          signals.calibration_error,
                          1,
                          signals.coverage,
                          signals.centered,
                          signals.gyro_calibrated};
        FactoryStatus result = signals.result;
        bool ok = result == FACTORY_STATUS_OK;
        signals.factory = false;
        build_reply(CMD_FACTORY, result, ok ? data : NULL, ok ? sizeof(data) : 0, frame);
        send_reply(frame);
    }
}
