#include "channels.h"
#include "engine.h"
#include "stream.h"
#include <string.h>

static void refresh_stream_gains(void)
{
    set_stream_gains(engine.trigger[0].mode == TRIGGER_STREAM ? engine.trigger[0].gain : 64,
                     engine.trigger[1].mode == TRIGGER_STREAM ? engine.trigger[1].gain : 64,
                     engine.grip[0].mode == GRIP_STREAM ? engine.grip[0].gain : 64,
                     engine.grip[1].mode == GRIP_STREAM ? engine.grip[1].gain : 64);
}

static int set_channel(uint8_t side, bool grip, uint8_t mode, const uint8_t *data, uint8_t size)
{
    if (side > 1)
        return -1;
    if (grip) {
        GripChannel *channel = &engine.grip[side];
        switch (mode) {
            case GRIP_OFF:
                channel->mode = GRIP_OFF;
                configure_grip_wave(side, 0, 0);
                break;
            case GRIP_WAVE:
                if (size < 1)
                    return -3;
                channel->mode = GRIP_WAVE;
                channel->gain = data[0];
                configure_grip_wave(side, 1, data[0]);
                break;
            case GRIP_STREAM:
                if (!grip_stream)
                    return -4;
                if (size < 2)
                    return -3;
                channel->mode = GRIP_STREAM;
                channel->gain = 64;
                channel->flags = data[1];
                configure_grip_wave(side, 0, 0);
                refresh_stream_gains();
                break;
            default:
                return -2;
        }
        set_grip_mode(side, mode);
        return 0;
    }
    TriggerChannel *channel = &engine.trigger[side];
    switch (mode) {
        case TRIGGER_OFF:
            channel->mode = TRIGGER_OFF;
            configure_trigger_wave(side, 0, 0, 6);
            trigger_reset(side);
            break;
        case TRIGGER_PROGRAM: {
            if (size < 10)
                return -3;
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
                program.release = program.press > 10 ? program.press - 10 : 0;
            channel->program = program;
            load_trigger_program(side, &program);
            configure_trigger_wave(side, 0, 0, 6);
            break;
        }
        case TRIGGER_WAVE:
            if (size < 3)
                return -3;
            channel->mode = TRIGGER_WAVE;
            memcpy(channel->parameters, data, 2);
            channel->threshold = data[2];
            trigger_reset(side);
            configure_trigger_wave(side, 2, data[1], data[2]);
            break;
        case TRIGGER_STREAM:
            if (size < 2)
                return -3;
            channel->mode = TRIGGER_STREAM;
            channel->start = 6;
            channel->gain = 64;
            channel->threshold = size >= 3 ? data[2] : 0;
            channel->flags = size >= 4 ? data[3] : 0;
            trigger_reset(side);
            configure_trigger_wave(side, 0, 0, 6);
            set_stream_thresholds(6, 6);
            refresh_stream_gains();
            break;
        case TRIGGER_EFFECT: {
            if (size < 4)
                return -3;
            int result = select_effect(side, data[0], data[1], data[2], data[3]);
            if (result)
                return result;
            channel->mode = TRIGGER_EFFECT;
            memcpy(channel->parameters, data, 4);
            configure_trigger_wave(side, 0, 0, 6);
            break;
        }
        default:
            return -2;
    }
    enable_trigger_stream(side, mode == TRIGGER_STREAM);
    return 0;
}

static inline int apply_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters,
                               uint8_t size)
{
    uint8_t grip = (channel & 0xf0) == HAPTIC_GRIP;
    uint8_t side = channel & 0xf;
    if (!grip && (channel & 0xf0))
        return -1;
    int result;
    if (side == HAPTIC_BOTH) {
        result = set_channel(0, grip, mode, parameters, size);
        if (result < 0)
            return result;
        result = set_channel(1, grip, mode, parameters, size);
        if (result)
            return result;
        refresh_stream_gains();
        return 0;
    } else if (side <= 1) {
        result = set_channel(side, grip, mode, parameters, size);
    } else {
        return -1;
    }
    if (!result)
        refresh_stream_gains();
    return result;
}

static inline int apply_grip(uint8_t side, const HapticProfile *profile)
{
    if (side > HAPTIC_RIGHT || !profile)
        return -1;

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

int set_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size)
{
    return apply_effect(channel, mode, parameters, size);
}
