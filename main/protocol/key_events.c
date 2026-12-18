#include "key_events.h"
#include "command.h"
#include "log.h"
#include "input/buttons.h"
#include <string.h>

extern const char enable_key_event[], disable_key_event[];
extern const char log_key_on[], log_key_off[], log_key_bad_length[];
extern const char log_keyboard_state[], log_key_down[], log_key_up[];

static uint8_t enabled;
static uint8_t previous[4];
static uint8_t initialized;
static uint8_t left_pressed, right_pressed;

static int key_command(uint8_t command, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    char text[MAX_REQUEST];
    memset(text, 0, sizeof(text));
    if (size)
        memcpy(text, data, size >= sizeof(text) ? sizeof(text) - 1 : size);
    uint8_t status = 0;
    if (!strcmp(text, enable_key_event)) {
        initialized = 0;
        enabled = 1;
        trace_log(log_key_on);
    } else if (!strcmp(text, disable_key_event)) {
        enabled = 0;
        trace_log(log_key_off);
    } else {
        trace_log(log_key_bad_length, size);
        status = 3;
    }
    build_reply(0x20, status, NULL, 0, reply);
    return REPORT_SIZE;
}

void key_events_init(void)
{
    enabled = 0;
    memset(previous, 0, sizeof(previous));
    initialized = 0;
    left_pressed = 0;
    right_pressed = 0;
}

void register_key_events(void)
{
    register_command(0x20, key_command);
}

static uint32_t event_mask(const Controls *controls)
{
    uint32_t buttons = controls->buttons.mask;
    uint8_t lt = controls->lt, rt = controls->rt;

    if (!left_pressed) {
        if (lt >= 128)
            left_pressed = 1;
    } else if (lt <= 112) {
        left_pressed = 0;
    }
    if (!right_pressed) {
        if (rt >= 128)
            right_pressed = 1;
    } else if (rt <= 112) {
        right_pressed = 0;
    }
    if (left_pressed)
        buttons |= 1u << GP_LT;
    if (right_pressed)
        buttons |= 1u << GP_RT;

    return buttons;
}

void report_key_events(const Inputs *inputs)
{
    if (!inputs)
        return;
    const Controls *controls = &inputs->controls;
    uint32_t buttons = event_mask(controls);
    uint8_t current[sizeof(buttons)];
    memcpy(current, &buttons, sizeof(current));
    if (!initialized) {
        memcpy(previous, current, sizeof(previous));
        initialized = 1;
        const uint8_t *bytes = controls->buttons.bytes;
        trace_log(log_keyboard_state, bytes[0], bytes[1], bytes[2], bytes[3]);
        return;
    }
    if (!enabled) {
        memcpy(previous, current, sizeof(previous));
        return;
    }

    for (uint8_t i = 0; i < sizeof(current); ++i) {
        uint8_t changed = current[i] ^ previous[i];
        if (!changed)
            continue;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            uint8_t mask = 1u << bit;
            uint8_t index = i * 8 + bit;
            if (!(changed & mask))
                continue;
            const char *name = button_names[index];
            if (current[i] & mask)
                queue_notice(log_key_down, name);
            else
                queue_notice(log_key_up, name);
        }
    }
    memcpy(previous, current, sizeof(previous));
}
