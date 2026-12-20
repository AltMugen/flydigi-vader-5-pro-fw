#include "channels.h"
#include "engine.h"
#include "stream.h"
#include "haptics/units.h"
#include <string.h>

static void refresh_stream_gains(void)
{
    set_stream_gains(engine.trigger[0].mode == TRIGGER_STREAM ? engine.trigger[0].gain : GAIN_UNITY,
                     engine.trigger[1].mode == TRIGGER_STREAM ? engine.trigger[1].gain : GAIN_UNITY,
                     engine.grip[0].mode == GRIP_STREAM ? engine.grip[0].gain : GAIN_UNITY,
                     engine.grip[1].mode == GRIP_STREAM ? engine.grip[1].gain : GAIN_UNITY);
}

/* The fewest parameter bytes each mode reads, for the triggers and then for
 * the grips. */
static const uint8_t min_length[2][TRIGGER_MODES] = {
    {
        [TRIGGER_OFF] = 0,
        [TRIGGER_PROGRAM] = 10,
        [TRIGGER_WAVE] = 3,
        [TRIGGER_STREAM] = 2,
        [TRIGGER_EFFECT] = 4,
    },
    {
        [GRIP_OFF] = 0,
        [GRIP_WAVE] = 1,
        [GRIP_STREAM] = 2,
    },
};

int check_parameters(bool grip, uint8_t mode, uint8_t length)
{
    if (mode >= (grip ? GRIP_MODES : TRIGGER_MODES))
        return HAPTIC_BAD_MODE;
    if (length < min_length[grip][mode])
        return HAPTIC_TOO_SHORT;
    return HAPTIC_OK;
}

static int set_channel(uint8_t side, bool grip, uint8_t mode, const uint8_t *data, uint8_t size)
{
    if (side > 1)
        return HAPTIC_BAD_CHANNEL;
    if (grip && mode == GRIP_STREAM && !grip_stream)
        return HAPTIC_UNAVAILABLE;
    int status = check_parameters(grip, mode, size);
    if (status)
        return status;
    if (grip) {
        GripChannel *channel = &engine.grip[side];
        switch (mode) {
            case GRIP_OFF:
                channel->mode = GRIP_OFF;
                break;
            case GRIP_WAVE:
                channel->mode = GRIP_WAVE;
                channel->gain = data[0];
                break;
            case GRIP_STREAM:
                channel->mode = GRIP_STREAM;
                channel->gain = GAIN_UNITY;
                channel->flags = data[1];
                refresh_stream_gains();
                break;
            default:
                return HAPTIC_BAD_MODE;
        }
        set_grip_mode(side, mode);
        return HAPTIC_OK;
    }
    TriggerChannel *channel = &engine.trigger[side];
    switch (mode) {
        case TRIGGER_OFF:
            channel->mode = TRIGGER_OFF;
            trigger_reset(side);
            break;
        case TRIGGER_PROGRAM: {
            channel->mode = TRIGGER_PROGRAM;
            TriggerProgram program = {0};
            program.type = data[0];
            program.press = data[1];
            program.release = data[2];
            program.sustained = data[3];
            program.gap = data[4];
            program.gain = data[5];
            program.start_gain = data[6];
            program.end_gain = data[7];
            program.effect = data[8];
            program.release_effect = data[9];
            if (!program.sustained && program.release >= program.press)
                program.release =
                    program.press > RELEASE_HYSTERESIS ? program.press - RELEASE_HYSTERESIS : 0;
            channel->program = program;
            load_trigger_program(side, &program);
            break;
        }
        case TRIGGER_WAVE:
            channel->mode = TRIGGER_WAVE;
            memcpy(channel->parameters, data, 2);
            channel->threshold = data[2];
            trigger_reset(side);
            break;
        case TRIGGER_STREAM:
            channel->mode = TRIGGER_STREAM;
            channel->start = 6;
            channel->gain = GAIN_UNITY;
            channel->threshold = size >= 3 ? data[2] : 0;
            channel->flags = size >= 4 ? data[3] : 0;
            trigger_reset(side);
            set_stream_thresholds(6, 6);
            refresh_stream_gains();
            break;
        case TRIGGER_EFFECT: {
            int result = select_effect(side, data[0], data[1], data[2], data[3]);
            if (result)
                return result;
            channel->mode = TRIGGER_EFFECT;
            memcpy(channel->parameters, data, 4);
            break;
        }
        default:
            return HAPTIC_BAD_MODE;
    }
    enable_trigger_stream(side, mode == TRIGGER_STREAM);
    return HAPTIC_OK;
}

bool parse_channel(uint8_t channel, Target *target)
{
    uint8_t group = channel & 0xf0, which = channel & 0x0f;
    target->grip = group == HAPTIC_GRIP;
    if (which == HAPTIC_LEFT || which == HAPTIC_RIGHT) {
        target->sides[0] = which;
        target->sides[1] = which;
        target->count = 1;
    } else {
        target->sides[0] = HAPTIC_LEFT;
        target->sides[1] = HAPTIC_RIGHT;
        target->count = 2;
    }
    return (target->grip || !group) && which <= HAPTIC_BOTH;
}

/* The first side that refuses the effect ends the call, so a refusal on the
 * right leaves the left changed. */
static inline int apply_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters,
                               uint8_t size)
{
    Target target;
    if (!parse_channel(channel, &target))
        return HAPTIC_BAD_CHANNEL;
    for (uint8_t i = 0; i < target.count; ++i) {
        int result = set_channel(target.sides[i], target.grip, mode, parameters, size);
        if (result)
            return result;
    }
    refresh_stream_gains();
    return HAPTIC_OK;
}

static inline int apply_grip(uint8_t side, const HapticProfile *profile)
{
    if (side > HAPTIC_RIGHT || !profile)
        return HAPTIC_BAD_CHANNEL;

    uint8_t target = side ? HAPTIC_GRIP | HAPTIC_RIGHT : HAPTIC_GRIP | HAPTIC_LEFT;
    uint8_t mode;
    const uint8_t *level;
    if (custom_grip[side]) {
        mode = overrides.grips[side].mode;
        level = &overrides.grips[side].level;
    } else {
        mode = profile->grips[side].mode;
        level = &profile->grips[side].level;
    }
    return apply_effect(target, mode, level, 1);
}

void load_grip(uint8_t side, const HapticProfile *profile)
{
    apply_grip(side, profile);
}

static const uint8_t trigger_filter[4] = {
    0,
    64,
    1,
    0,
};

static const uint8_t trigger_range[4] = {
    1,
    180,
    0,
    50,
};

static const uint8_t trigger_press[4] = {
    0,
    180,
    20,
    1,
};

enum { NO_PRESET = -1000 };

static int apply_preset(uint8_t side, const HapticProfile *profile)
{
    switch (profile->presets[side].type) {
        case 1:
        case 3:
            return set_effect(side, TRIGGER_WAVE, trigger_filter, 3);
        case 2:
            return set_effect(side, TRIGGER_EFFECT, trigger_range, 4);
        case 4:
            return set_effect(side, TRIGGER_EFFECT, trigger_press, 4);
        default:
            return NO_PRESET;
    }
}

static inline int apply_trigger(uint8_t side, const HapticProfile *profile)
{
    if (side > HAPTIC_RIGHT || !profile)
        return HAPTIC_BAD_CHANNEL;

    if (custom_trigger[side]) {
        const TriggerEffect *effect = &overrides.triggers[side];
        return set_effect(side, effect->mode, effect->parameters, sizeof effect->parameters);
    }
    int result = apply_preset(side, profile);
    if (result != NO_PRESET)
        return result;

    const TriggerEffect *effect = &profile->triggers[side];
    return set_effect(side, effect->mode, effect->parameters, sizeof effect->parameters);
}

void load_trigger(uint8_t side, const HapticProfile *profile)
{
    apply_trigger(side, profile);
}

int set_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size)
{
    return apply_effect(channel, mode, parameters, size);
}
