#include "protocol/handlers.h"
#include "protocol/command.h"
#include "input/stick_pipeline.h"
#include "system/live_records.h"
#include "system/settings.h"
#include "system/stick_filters.h"

/* 7.1 Main command 13, payload selector and enabled byte.  The 7.1
 * selector 3 (motion debounce) is a no-op on this model, and unrelated
 * selectors have not been restored. Do not advertise them in command 03. */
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
    uint8_t flags = stick_filters();
    const GlobalConfig *global = &settings()->global;
    uint8_t payload[8] = {
        HAS_DEBOUNCE | HAS_AUTO_CENTER | HAS_REBOUND,
        ((flags & STICK_JITTER) ? HAS_DEBOUNCE : 0) | (global->auto_center ? HAS_AUTO_CENTER : 0) |
            ((flags & STICK_REBOUND) ? HAS_REBOUND : 0),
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
    switch (data[0]) {
        case JOYSTICK_DEBOUNCE:
            set_stick_filter(STICK_JITTER, data[1]);
            break;
        case JOYSTICK_AUTO_CENTER: {
            /* SS4 can issue this independently of debounce. Both commands
             * and the existing 7.2 option use the actual global flag. */
            GlobalConfig global = settings()->global;
            global.auto_center = data[1];
            update_global(&global, SAVE_LATER);
            break;
        }
        case JOYSTICK_REBOUND:
            set_stick_filter(STICK_REBOUND, data[1]);
            break;
        default:
            return 0;
    }
    /* The old Main replies in-place: byte 5 retains the enabled byte, not
     * the selector. Do not invent a different legacy acknowledgment. */
    return reply_data(cmd, data + 1, 1, reply);
}
