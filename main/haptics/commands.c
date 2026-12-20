#include "haptics/commands.h"
#include "haptics/haptics.h"
#include "haptics/notify.h"
#include "haptics/required.h"
#include "haptics/stats.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/motors.h"
#include <string.h>

/* Command 0x53 as the host sends it. What parameters holds depends on the mode,
 * and its length on how many bytes came. */
typedef struct {
    uint8_t area; /* what the mode is for, one of the two below */
    uint8_t channel, mode;
    uint8_t parameters[];
} MotorCommand;

_Static_assert(sizeof(MotorCommand) == 3, "motor command header");

enum {
    AREA_PROFILE = 0, /* the selected slot's profile, which is edited and saved */
    AREA_OVERRIDE = 1 /* until the host ends it or the controller restarts */
};

static bool is_stored(bool grip, uint8_t mode)
{
    if (grip)
        return mode != GRIP_STREAM;
    return mode != TRIGGER_STREAM && mode != TRIGGER_EFFECT;
}

/* Saves the mode as what the profile plays on the target's sides. Parameters
 * that did not come are stored as 0. */
static HapticStatus edit_profile(const Target *target, uint8_t mode, const uint8_t *parameters,
                                 uint8_t length)
{
    if (!is_stored(target->grip, mode))
        return HAPTIC_NOT_STORED;

    HapticProfile profile = *haptic_profile();
    for (uint8_t i = 0; i < target->count; ++i) {
        Side side = target->sides[i];
        if (target->grip) {
            profile.grips[side].mode = mode;
            profile.grips[side].level = length ? parameters[0] : 0;
        } else {
            TriggerEffect *effect = &profile.triggers[side];
            uint8_t limit = sizeof effect->parameters;
            effect->mode = mode;
            memset(effect->parameters, 0, limit);
            memcpy(effect->parameters, parameters, length > limit ? limit : length);
        }
    }
    profile.version = HAPTIC_PROFILE_VERSION;
    profile.reserved = 0;
    save_haptic_profile(&profile);
    request_haptics_reload(target->grip ? RELOAD_GRIPS : RELOAD_TRIGGERS);
    return HAPTIC_OK;
}

HapticStatus motor_control(const uint8_t *data, uint8_t size)
{
    if (!data || size < sizeof(MotorCommand))
        return HAPTIC_BAD_CHANNEL;
    const MotorCommand *command = (const MotorCommand *)data;
    uint8_t length = size - sizeof *command;
    /* A byte that names no channel still edits the profile, as parse_channel()
     * reads it. Only an override refuses it. */
    Target target;
    (void)parse_channel(command->channel, &target);
    HapticStatus status = check_parameters(target.grip, command->mode, length);
    if (status)
        return status;
    switch (command->area) {
        case AREA_PROFILE:
            return edit_profile(&target, command->mode, command->parameters, length);
        case AREA_OVERRIDE:
            return override_channel_mode(command->channel, command->mode,
                                         length ? command->parameters : NULL, length);
        default:
            return HAPTIC_UNAVAILABLE;
    }
}

void timed_motor(const uint8_t *data)
{
    const StreamPacket *packet = (const StreamPacket *)data;
    if (packet->flags & (STREAM_TRIGGERS | STREAM_GRIPS)) {
        count_motor_packet(true);
        motor_stream_play(packet);
    } else {
        count_motor_packet(false);
    }
}

/* Kept from the factory image, unused: motors_busy() always answers false. */
bool motor_playing(void)
{
    return motors_busy();
}
