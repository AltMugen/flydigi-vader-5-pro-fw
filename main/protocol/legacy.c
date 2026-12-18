#include "legacy.h"
#include "transport.h"
#include "command.h"
#include <string.h>

static Inputs latest, reported;
uint8_t legacy_controls[12];
uint8_t legacy_feedback[4];
uint8_t legacy_keyboard[8];

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending)
{
    if (!frame)
        return 0;
    if (priority == 1)
        queue_priority(frame);
    else
        queue_frame(frame, allow_pending != 0);
    return 1;
}

void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size)
{
    memset(frame, 0, REPORT_SIZE);
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = command;
    frame[3] = size;
    if (payload && size)
        memcpy(frame + 4, payload, size > MAX_REQUEST ? MAX_REQUEST : size);
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
}

void save_inputs(const Inputs *inputs)
{
    if (!inputs)
        return;
    latest = *inputs;
    reported = *inputs;
    if (inputs->controls.mapped.valid)
        update_legacy_reports(inputs);
}

const Inputs *latest_inputs(void)
{
    return &latest;
}

const Inputs *reported_inputs(void)
{
    return &reported;
}

uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_controls)
        return 0;
    memcpy(out, legacy_controls, sizeof legacy_controls);
    return sizeof legacy_controls;
}

uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_feedback)
        return 0;
    memcpy(out, legacy_feedback, sizeof legacy_feedback);
    return sizeof legacy_feedback;
}

uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_keyboard)
        return 0;
    memcpy(out, legacy_keyboard, sizeof legacy_keyboard);
    return sizeof legacy_keyboard;
}
