#include "protocol/handlers.h"
#include "protocol/command.h"
#include "input/stick_pipeline.h"
#include "system/live_records.h"
#include "system/rebound_config.h"
#include "system/settings.h"
#include "system/stick_config.h"

/* Restored 7.1 Main-side selectors. The former private GPA6 DBCF/RBCF
 * records use the same queues and persistence; there is no second policy. */
enum {
    JOYSTICK_DEBOUNCE = 5,
    JOYSTICK_AUTO_CENTER = 6,
    JOYSTICK_REBOUND = 7,
    HAS_DEBOUNCE = 1 << 4,
    HAS_AUTO_CENTER = 1 << 5,
    HAS_REBOUND = 1 << 6,
};

int get_stick_options(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size)
        return 0;
    const GlobalConfig *global = &settings()->global;
    uint8_t payload[8] = {
        HAS_DEBOUNCE | HAS_AUTO_CENTER | HAS_REBOUND,
        (stick_debounce_enabled() ? HAS_DEBOUNCE : 0) |
            (global->auto_center ? HAS_AUTO_CENTER : 0) |
            (stick_rebound_enabled() ? HAS_REBOUND : 0),
        0,
        0,
        global->sleep_minutes,
    };
    return reply_data(cmd, payload, sizeof payload, reply);
}

int set_stick_options(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size != 2 || data[1] > 1)
        return 0;
    bool accepted;
    switch (data[0]) {
        case JOYSTICK_DEBOUNCE:
            accepted = dbcf_set_enabled(data[1]);
            break;
        case JOYSTICK_AUTO_CENTER: {
            GlobalConfig global = settings()->global;
            if (global.auto_center != data[1]) {
                global.auto_center = data[1];
                update_global(&global, SAVE_LATER);
            }
            accepted = true;
            break;
        }
        case JOYSTICK_REBOUND:
            accepted = rbcf_set_enabled(data[1]);
            break;
        default:
            return 0;
    }
    if (!accepted)
        return reply_status(cmd, REPLY_UNAVAILABLE, reply);
    /* Preserve the original value echo. Filter ACK means queue accepted;
     * command 03 reports effective state only after verified persistence. */
    return reply_data(cmd, data + 1, 1, reply);
}
