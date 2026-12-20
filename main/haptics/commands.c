#include "commands.h"
#include "engine.h"
#include "channels.h"
#include "stats.h"
#include "stream.h"
#include "driver/motors.h"
#include "storage/records.h"
#include "system/settings.h"
#include <string.h>

static inline int check_mode(uint8_t channel, uint8_t mode, uint8_t length)
{
    if ((channel & 0xf0) == HAPTIC_GRIP) {
        switch (mode) {
            case GRIP_OFF:
                break;
            case GRIP_WAVE:
                if (length < 1)
                    return -3;
                break;
            case GRIP_STREAM:
                if (length < 2)
                    return -3;
                break;
            default:
                return -2;
        }
    } else {
        switch (mode) {
            case TRIGGER_OFF:
                break;
            case TRIGGER_PROGRAM:
                if (length < 10)
                    return -3;
                break;
            case TRIGGER_WAVE:
                if (length < 3)
                    return -3;
                break;
            case TRIGGER_STREAM:
                if (length < 2)
                    return -3;
                break;
            case TRIGGER_EFFECT:
                if (length < 4)
                    return -3;
                break;
            default:
                return -2;
        }
    }
    return 0;
}

int motor_control(const uint8_t *data, uint8_t size)
{
    if (!data || size < 3)
        return -1;
    uint8_t area = data[0], channel = data[1], mode = data[2];
    const uint8_t *parameters = size > 3 ? data + 3 : NULL;
    uint8_t length = size - 3;
    int status = check_mode(channel, mode, length);
    if (status)
        return status;
    if (area == 1)
        return override_effect(channel, mode, parameters, length);
    if (area)
        return -4;

    uint8_t group = (channel & 0xf0) == HAPTIC_GRIP ? UPDATE_GRIPS : UPDATE_TRIGGERS;
    uint8_t side = channel & 15;
    HapticProfile profile = *haptic_profile();
    uint8_t sides[2], count;
    if (side == HAPTIC_LEFT) {
        sides[0] = HAPTIC_LEFT;
        count = 1;
    } else if (side == HAPTIC_RIGHT) {
        sides[0] = HAPTIC_RIGHT;
        count = 1;
    } else {
        sides[0] = HAPTIC_LEFT;
        sides[1] = HAPTIC_RIGHT;
        count = 2;
    }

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
            return -5;
    } else {
        for (uint8_t i = 0; i < count; ++i) {
            GripEffect *grip = &profile.grips[sides[i]];
            grip->mode = mode;
            grip->level = length && parameters ? parameters[0] : 0;
        }
        if (mode == GRIP_STREAM)
            return -5;
    }

    profile.version = 2;
    profile.reserved = 0;
    update_record(KEY_AUDIO + settings()->slot, &profile, sizeof profile, 30000);
    refresh_haptics(group);
    return 0;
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
