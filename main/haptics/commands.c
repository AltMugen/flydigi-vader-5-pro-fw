#include "haptics/commands.h"
#include "haptics/haptics.h"
#include "haptics/notify.h"
#include "haptics/required.h"
#include "haptics/stats.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/motors.h"
#include <string.h>

/* The first byte of command 0x53: what the mode is for. */
enum {
    AREA_PROFILE = 0, /* the selected slot's profile, which is edited and saved */
    AREA_OVERRIDE = 1 /* until the host ends it or the controller restarts */
};

HapticStatus motor_control(const uint8_t *data, uint8_t size)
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
    HapticStatus status = check_parameters(target.grip, mode, length);
    if (status)
        return status;
    if (area == AREA_OVERRIDE)
        return override_channel_mode(channel, mode, parameters, length);
    if (area != AREA_PROFILE)
        return HAPTIC_UNAVAILABLE;

    uint8_t group = target.grip ? UPDATE_GRIPS : UPDATE_TRIGGERS;
    HapticProfile profile = *haptic_profile();
    const Side *sides = target.sides;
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

    profile.version = HAPTIC_PROFILE_VERSION;
    profile.reserved = 0;
    save_haptic_profile(&profile);
    refresh_haptics(group);
    return HAPTIC_OK;
}

void timed_motor(const uint8_t *data)
{
    uint8_t flags = data[0];
    if (((flags >> 2) | (flags >> 3) | (flags >> 4)) & 1) {
        count_motor_packet(true);
        motor_stream_play(data);
    } else {
        count_motor_packet(false);
    }
}

/* Kept from the factory image, unused: motors_busy() always answers false. */
bool motor_playing(void)
{
    return motors_busy();
}
