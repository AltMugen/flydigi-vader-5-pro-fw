#include "commands.h"
#include "engine.h"
#include "channels.h"
#include "stats.h"
#include "stream.h"
#include "haptics/units.h"
#include "base/motors.h"
#include <string.h>

static inline int check_mode(bool grip, uint8_t mode, uint8_t length)
{
    if (grip) {
        switch (mode) {
            case GRIP_OFF:
                break;
            case GRIP_WAVE:
                if (length < 1)
                    return HAPTIC_TOO_SHORT;
                break;
            case GRIP_STREAM:
                if (length < 2)
                    return HAPTIC_TOO_SHORT;
                break;
            default:
                return HAPTIC_BAD_MODE;
        }
    } else {
        switch (mode) {
            case TRIGGER_OFF:
                break;
            case TRIGGER_PROGRAM:
                if (length < 10)
                    return HAPTIC_TOO_SHORT;
                break;
            case TRIGGER_WAVE:
                if (length < 3)
                    return HAPTIC_TOO_SHORT;
                break;
            case TRIGGER_STREAM:
                if (length < 2)
                    return HAPTIC_TOO_SHORT;
                break;
            case TRIGGER_EFFECT:
                if (length < 4)
                    return HAPTIC_TOO_SHORT;
                break;
            default:
                return HAPTIC_BAD_MODE;
        }
    }
    return HAPTIC_OK;
}

int motor_control(const uint8_t *data, uint8_t size)
{
    if (!data || size < 3)
        return HAPTIC_BAD_CHANNEL;
    uint8_t area = data[0], channel = data[1], mode = data[2];
    const uint8_t *parameters = size > 3 ? data + 3 : NULL;
    uint8_t length = size - 3;
    /* A byte that names no channel still edits the profile, as parse_channel()
     * reads it. Only an override refuses it. */
    Target target;
    (void)parse_channel(channel, &target);
    int status = check_mode(target.grip, mode, length);
    if (status)
        return status;
    if (area == 1)
        return override_effect(channel, mode, parameters, length);
    if (area)
        return HAPTIC_UNAVAILABLE;

    uint8_t group = target.grip ? UPDATE_GRIPS : UPDATE_TRIGGERS;
    HapticProfile profile = *haptic_profile();
    const uint8_t *sides = target.sides;
    uint8_t count = target.count;

    if (group == UPDATE_TRIGGERS) {
        uint8_t limit = sizeof profile.triggers[0].parameters;
        uint8_t bytes = length > limit ? limit : length;
        for (uint8_t i = 0; i < count; ++i) {
            TriggerEffect *effect = &profile.triggers[sides[i]];
            effect->mode = mode;
            memset(effect->parameters, 0, sizeof effect->parameters);
            if (length && parameters)
                memcpy(effect->parameters, parameters, bytes);
        }
        if (mode == TRIGGER_STREAM || mode == TRIGGER_EFFECT)
            return HAPTIC_NOT_STORED;
    } else {
        for (uint8_t i = 0; i < count; ++i) {
            GripEffect *grip = &profile.grips[sides[i]];
            grip->mode = mode;
            grip->level = length && parameters ? parameters[0] : 0;
        }
        if (mode == GRIP_STREAM)
            return HAPTIC_NOT_STORED;
    }

    profile.version = PROFILE_VERSION;
    profile.reserved = 0;
    save_haptic_profile(&profile);
    refresh_haptics(group);
    return HAPTIC_OK;
}

void timed_motor(const uint8_t *data)
{
    uint8_t flags = data[0];
    if (((flags >> 2) | (flags >> 3) | (flags >> 4)) & 1) {
        count_motor_packet(1);
        stream_motor_packet(data);
    } else {
        count_motor_packet(0);
    }
}

uint8_t motor_playing(void)
{
    return motors_busy();
}
