#include "protocol/key_events.h"
#include "base/buttons.h"
#include "base/ram_code.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include <stdbool.h>
#include <string.h>

/* By button number, see enum Button in base/buttons.h. A host knows them by
 * these names. */
static const char *const button_names[32] = {
    "GP_DPAD_UP", "GP_DPAD_RIGHT", "GP_DPAD_DOWN", "GP_DPAD_LEFT", "GP_A",    "GP_B",
    "GP_SELECT",  "GP_X",          "GP_Y",         "GP_START",     "GP_LB",   "GP_RB",
    "GP_LT",      "GP_RT",         "GP_THL",       "GP_THR",       "GP_C",    "GP_Z",
    "GP_M1",      "GP_M2",         "GP_M3",        "GP_M4",        "GP_M5",   "GP_M6",
    "GP_MENU",    "GP_MODE",       "GP_BACK",      "GP_HOME",      "GP_KEYW", "GP_KEYA",
    "GP_KEYS",    "GP_KEYD",
};

static struct {
    bool enabled;     /* the host asked for the KEY_DOWN and KEY_UP notices */
    bool initialized; /* previous holds a pass to compare with */
    /* The triggers as keys, each with a hysteresis of its own. */
    bool left_pressed;
    bool right_pressed;
    uint8_t previous[4]; /* the buttons of the last pass, as the bytes of their mask */
} key_events;

int key_command(uint8_t command, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    char text[MAX_REQUEST];
    memset(text, 0, sizeof(text));
    if (size)
        memcpy(text, data, size >= sizeof(text) ? sizeof(text) - 1 : size);
    ReplyStatus status = REPLY_OK;
    if (!strcmp(text, "ENABLE_KEY_EVENT")) {
        key_events.initialized = false;
        key_events.enabled = true;
        trace_log("E0 ENABLE ok");
    } else if (!strcmp(text, "DISABLE_KEY_EVENT")) {
        key_events.enabled = false;
        trace_log("E0 DISABLE ok");
    } else {
        trace_log("E0 ERR plen=%u", size);
        status = REPLY_UNKNOWN;
    }
    return reply_status(CMD_KEY_EVENTS, status, reply);
}

void key_events_init(void)
{
    key_events.enabled = false;
    memset(key_events.previous, 0, sizeof(key_events.previous));
    key_events.initialized = false;
    key_events.left_pressed = false;
    key_events.right_pressed = false;
}

static uint32_t event_mask(const Controls *controls)
{
    uint32_t buttons = controls->buttons.mask;
    uint8_t lt = controls->lt, rt = controls->rt;

    if (!key_events.left_pressed) {
        if (lt >= 128)
            key_events.left_pressed = true;
    } else if (lt <= 112) {
        key_events.left_pressed = false;
    }
    if (!key_events.right_pressed) {
        if (rt >= 128)
            key_events.right_pressed = true;
    } else if (rt <= 112) {
        key_events.right_pressed = false;
    }
    if (key_events.left_pressed)
        buttons |= 1u << GP_LT;
    if (key_events.right_pressed)
        buttons |= 1u << GP_RT;

    return buttons;
}

RAM_CODE void report_key_events(const Inputs *inputs)
{
    const Controls *controls = &inputs->controls;
    uint32_t buttons = event_mask(controls);
    uint8_t current[sizeof(buttons)];
    memcpy(current, &buttons, sizeof(current));
    if (!key_events.initialized) {
        memcpy(key_events.previous, current, sizeof(key_events.previous));
        key_events.initialized = true;
        const uint8_t *bytes = controls->buttons.bytes;
        trace_log("KB base %02X%02X%02X%02X", bytes[0], bytes[1], bytes[2], bytes[3]);
        return;
    }
    if (!key_events.enabled) {
        memcpy(key_events.previous, current, sizeof(key_events.previous));
        return;
    }

    for (uint8_t i = 0; i < sizeof(current); ++i) {
        uint8_t changed = current[i] ^ key_events.previous[i];
        if (!changed)
            continue;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            uint8_t mask = 1u << bit;
            uint8_t index = i * 8 + bit;
            if (!(changed & mask))
                continue;
            const char *name = button_names[index];
            if (current[i] & mask)
                queue_notice("KEY_DOWN %s", name);
            else
                queue_notice("KEY_UP %s", name);
        }
    }
    memcpy(key_events.previous, current, sizeof(key_events.previous));
}
