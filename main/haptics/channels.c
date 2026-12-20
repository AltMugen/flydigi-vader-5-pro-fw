#include "haptics/channels.h"
#include "haptics/grips.h"
#include "haptics/required.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/util.h"
#include <string.h>

/* The travel below which a trigger that plays a host's stream is silent. */
enum { STREAM_THRESHOLD = 6 };

static ChannelState channels;

static void refresh_stream_gains(void)
{
    motor_stream_set_gains(
        channels.trigger[0].mode == TRIGGER_STREAM ? channels.trigger[0].gain : GAIN_UNITY,
        channels.trigger[1].mode == TRIGGER_STREAM ? channels.trigger[1].gain : GAIN_UNITY,
        channels.grip[0].mode == GRIP_STREAM ? channels.grip[0].gain : GAIN_UNITY,
        channels.grip[1].mode == GRIP_STREAM ? channels.grip[1].gain : GAIN_UNITY);
}

/* The fewest parameter bytes each mode reads, for the triggers and then for
 * the grips. */
static const uint8_t min_length[2][TRIGGER_MODES] = {
    {
        [TRIGGER_OFF] = 0,
        [TRIGGER_PROGRAM] = sizeof(TriggerProgram),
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

HapticStatus check_parameters(bool grip, uint8_t mode, uint8_t length)
{
    if (mode >= (grip ? GRIP_MODES : TRIGGER_MODES))
        return HAPTIC_BAD_MODE;
    if (length < min_length[grip][mode])
        return HAPTIC_TOO_SHORT;
    return HAPTIC_OK;
}

static HapticStatus set_grip(Side side, GripMode mode, const uint8_t *data)
{
    GripChannel *channel = &channels.grip[side];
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
    grips_enable_rumble(side, mode == GRIP_WAVE);
    return HAPTIC_OK;
}

/* The parameters of TRIGGER_PROGRAM are a TriggerProgram. One that plays once
 * has to let go above its press point, so a release point further down than
 * that is moved. */
static TriggerProgram read_program(const uint8_t *data)
{
    TriggerProgram program;
    memcpy(&program, data, sizeof program);
    if (!program.sustained && program.release >= program.press)
        program.release =
            program.press > RELEASE_HYSTERESIS ? program.press - RELEASE_HYSTERESIS : 0;
    return program;
}

static HapticStatus set_trigger(Side side, TriggerMode mode, const uint8_t *data, uint8_t size)
{
    TriggerChannel *channel = &channels.trigger[side];
    switch (mode) {
        case TRIGGER_OFF:
            channel->mode = TRIGGER_OFF;
            player_reset(side);
            break;
        case TRIGGER_PROGRAM:
            channel->mode = TRIGGER_PROGRAM;
            channel->program = read_program(data);
            player_load(side, &channel->program);
            break;
        case TRIGGER_WAVE:
            channel->mode = TRIGGER_WAVE;
            channel->start = data[0];
            channel->gain = data[1];
            channel->threshold = data[2];
            player_reset(side);
            break;
        case TRIGGER_STREAM:
            channel->mode = TRIGGER_STREAM;
            channel->start = STREAM_THRESHOLD;
            channel->gain = GAIN_UNITY;
            channel->threshold = size >= 3 ? data[2] : 0;
            channel->flags = size >= 4 ? data[3] : 0;
            player_reset(side);
            motor_stream_set_thresholds(STREAM_THRESHOLD, STREAM_THRESHOLD);
            refresh_stream_gains();
            break;
        case TRIGGER_EFFECT: {
            PlayerStatus selected = player_select(side, data[0], data[1], data[2], data[3]);
            if (selected != PLAYER_OK)
                return (HapticStatus)selected; /* the number goes to the host as it is */
            channel->mode = TRIGGER_EFFECT;
            memcpy(channel->parameters, data, sizeof channel->parameters);
            break;
        }
        default:
            return HAPTIC_BAD_MODE;
    }
    motor_stream_enable(side, mode == TRIGGER_STREAM);
    return HAPTIC_OK;
}

/* Not inlined: the emulator tests put their own in its place. */
__attribute__((noinline)) static HapticStatus set_channel(Side side, bool grip, uint8_t mode,
                                                          const uint8_t *data, uint8_t size)
{
    if (side >= SIDES)
        return HAPTIC_BAD_CHANNEL;
    if (grip && mode == GRIP_STREAM && !channels.grip_stream)
        return HAPTIC_UNAVAILABLE;
    HapticStatus status = check_parameters(grip, mode, size);
    if (status)
        return status;
    return grip ? set_grip(side, mode, data) : set_trigger(side, mode, data, size);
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
        target->sides[0] = LEFT;
        target->sides[1] = RIGHT;
        target->count = 2;
    }
    return (target->grip || !group) && which <= HAPTIC_BOTH;
}

HapticStatus set_channel_mode(uint8_t channel, uint8_t mode, const uint8_t *parameters,
                              uint8_t size)
{
    Target target;
    if (!parse_channel(channel, &target))
        return HAPTIC_BAD_CHANNEL;
    for (uint8_t i = 0; i < target.count; ++i) {
        HapticStatus result = set_channel(target.sides[i], target.grip, mode, parameters, size);
        if (result)
            return result;
    }
    refresh_stream_gains();
    return HAPTIC_OK;
}

void load_grip(Side side, const HapticProfile *profile)
{
    if (side >= SIDES || !profile)
        return;

    uint8_t target = side ? HAPTIC_GRIP | HAPTIC_RIGHT : HAPTIC_GRIP | HAPTIC_LEFT;
    uint8_t mode;
    const uint8_t *level;
    if (channels.custom_grip[side]) {
        mode = channels.overrides.grips[side].mode;
        level = &channels.overrides.grips[side].level;
    } else {
        mode = profile->grips[side].mode;
        level = &profile->grips[side].level;
    }
    set_channel_mode(target, mode, level, 1);
}

/* The effect that a profile's trigger preset stands for. A type that has
 * none, 0 or anything from 5 up, leaves the profile's own effect to play. */
typedef struct {
    uint8_t mode, size, parameters[4];
} Preset;

static const Preset presets[] = {
    [1] = {TRIGGER_WAVE, 3, {0, 64, 1, 0}},
    [2] = {TRIGGER_EFFECT, 4, {1, 180, 0, 50}},
    [3] = {TRIGGER_WAVE, 3, {0, 64, 1, 0}},
    [4] = {TRIGGER_EFFECT, 4, {0, 180, 20, 1}},
};

void load_trigger(Side side, const HapticProfile *profile)
{
    if (side >= SIDES || !profile)
        return;

    const TriggerEffect *effect = &profile->triggers[side];
    uint8_t type = profile->presets[side].type;
    if (channels.custom_trigger[side]) {
        effect = &channels.overrides.triggers[side];
    } else if (type < ARRAY_SIZE(presets) && presets[type].size) {
        const Preset *preset = &presets[type];
        set_channel_mode(side, preset->mode, preset->parameters, preset->size);
        return;
    }
    set_channel_mode(side, effect->mode, effect->parameters, sizeof effect->parameters);
}

/* Goes back to what the profile says on each side of the target. */
static void clear_override(const Target *target)
{
    const HapticProfile *profile = haptic_profile();
    for (uint8_t i = 0; i < target->count; ++i) {
        Side side = target->sides[i];
        if (target->grip) {
            channels.custom_grip[side] = false;
            channels.overrides.grips[side].mode = GRIP_OFF;
            channels.overrides.grips[side].level = 0;
            load_grip(side, profile);
        } else {
            channels.custom_trigger[side] = false;
            TriggerEffect *effect = &channels.overrides.triggers[side];
            effect->mode = TRIGGER_OFF;
            memset(effect->parameters, 0, sizeof effect->parameters);
            load_trigger(side, profile);
        }
    }
}

/* An override is kept only once the channel has taken the effect. */
static HapticStatus override_grip(uint8_t channel, const Target *target, uint8_t mode,
                                  const uint8_t *parameters, uint8_t size)
{
    if (mode != GRIP_STREAM)
        return HAPTIC_BAD_MODE;
    if (!parameters || check_parameters(true, mode, size) != HAPTIC_OK)
        return HAPTIC_TOO_SHORT;

    HapticStatus result = set_channel_mode(channel, mode, parameters, size);
    if (result)
        return result;

    for (uint8_t i = 0; i < target->count; ++i) {
        Side side = target->sides[i];
        channels.custom_grip[side] = true;
        channels.overrides.grips[side].mode = mode;
        channels.overrides.grips[side].level = parameters[0];
    }
    return HAPTIC_OK;
}

static HapticStatus override_trigger(uint8_t channel, const Target *target, uint8_t mode,
                                     const uint8_t *parameters, uint8_t size)
{
    if (mode != TRIGGER_STREAM && mode != TRIGGER_EFFECT)
        return HAPTIC_BAD_MODE;
    if (!parameters || check_parameters(false, mode, size) != HAPTIC_OK)
        return HAPTIC_TOO_SHORT;

    HapticStatus result = set_channel_mode(channel, mode, parameters, size);
    if (result)
        return result;

    for (uint8_t i = 0; i < target->count; ++i) {
        Side side = target->sides[i];
        channels.custom_trigger[side] = true;
        TriggerEffect *effect = &channels.overrides.triggers[side];
        effect->mode = mode;
        memset(effect->parameters, 0, sizeof effect->parameters);
        size_t length = size < sizeof effect->parameters ? size : sizeof effect->parameters;
        memcpy(effect->parameters, parameters, length);
    }
    return HAPTIC_OK;
}

/* Mode 0 ends an override, whichever motors the channel names. */
HapticStatus override_channel_mode(uint8_t channel, uint8_t mode, const uint8_t *parameters,
                                   uint8_t size)
{
    Target target;
    if (!parse_channel(channel, &target))
        return HAPTIC_BAD_CHANNEL;
    if (!mode) {
        clear_override(&target);
        return HAPTIC_OK;
    }
    if (target.grip)
        return override_grip(channel, &target, mode, parameters, size);
    return override_trigger(channel, &target, mode, parameters, size);
}

const HapticProfile *haptic_overrides(void)
{
    channels.overrides.version = HAPTIC_PROFILE_VERSION;
    return &channels.overrides;
}

TriggerMode trigger_mode(Side side)
{
    if (side >= SIDES)
        return TRIGGER_OFF;
    return channels.trigger[side].mode;
}

GripMode grip_mode(Side side)
{
    if (side >= SIDES)
        return GRIP_OFF;
    return channels.grip[side].mode;
}

uint32_t trigger_threshold(Side side)
{
    if (side >= SIDES)
        return 1;
    return channels.trigger[side].threshold;
}

bool has_grip_stream(void)
{
    return channels.grip_stream;
}

void channels_init(void)
{
    channels.grip_stream = false;
    memset(&channels.overrides, 0, sizeof channels.overrides);
    channels.overrides.version = HAPTIC_PROFILE_VERSION;
    memset(channels.custom_trigger, 0, sizeof channels.custom_trigger);
    memset(channels.custom_grip, 0, sizeof channels.custom_grip);
    for (uint8_t i = 0; i < 2; ++i) {
        channels.trigger[i].mode = TRIGGER_WAVE;
        channels.trigger[i].start = 0;
        channels.trigger[i].gain = GAIN_UNITY;
        channels.trigger[i].threshold = 1;
        channels.grip[i].mode = GRIP_WAVE;
        channels.grip[i].gain = GAIN_UNITY;
    }
}
