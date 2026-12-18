#include "channels.h"
#include "engine.h"

const ToneConfig tone_config = {1000, 160};

const uint8_t trigger_filter[4] = {
    0, 64, 1, 0,
};

const uint8_t trigger_range[4] = {
    1, 180, 0, 50,
};

const uint8_t trigger_press[4] = {
    0, 180, 20, 1,
};

const char log_grip[] = "RT g p%u c%u u%u";

const char log_trigger[] = "RT t p%u c%u u%u";

enum { NO_PRESET = -1000 };

static int apply_preset(uint8_t side, const HapticProfile *profile)
{
    switch (profile->presets[side].type) {
    case 1:
    case 3:
        return set_effect(side, 2, trigger_filter, 3);
    case 2:
        return set_effect(side, 4, trigger_range, 4);
    case 4:
        return set_effect(side, 4, trigger_press, 4);
    default:
        return NO_PRESET;
    }
}

static inline int apply_trigger(uint8_t side, const HapticProfile *profile)
{
    if (side > HAPTIC_RIGHT || !profile)
        return -1;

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
