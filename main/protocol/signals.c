#include "protocol/signals.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/factory_commands.h"
#include "protocol/keyboard.h"
#include "protocol/transport.h"
#include "protocol/companion.h"
#include "system/factory.h"
#include <stdbool.h>
#include <stddef.h>

/* The payload that ends FACTORY_CALIBRATE. */
typedef struct {
    uint8_t op;       /* FACTORY_CALIBRATE */
    uint8_t value;    /* CALIBRATION_END */
    uint8_t error;    /* FactoryError bits */
    uint8_t unknown;  /* always 1 */
    uint8_t coverage; /* Coverage bits */
    uint8_t centered; /* a bit for each stick axis */
    uint8_t gyro_calibrated;
} CalibrationReply;

_Static_assert(sizeof(CalibrationReply) == 7, "factory calibration reply");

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
        CalibrationReply data = {.op = FACTORY_CALIBRATE,
                                 .value = CALIBRATION_END,
                                 .error = signals.calibration_error,
                                 .unknown = 1,
                                 .coverage = signals.coverage,
                                 .centered = signals.centered,
                                 .gyro_calibrated = signals.gyro_calibrated};
        signals.factory = false;
        /* A FactoryStatus other than FACTORY_STATUS_OK goes out as the status. */
        build_reply(CMD_FACTORY, signals.result, &data, sizeof data, frame);
        send_reply(frame);
    }
}
