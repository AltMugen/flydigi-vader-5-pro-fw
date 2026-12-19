#include "layer.h"

_Bool validate_action(const uint8_t *action, uint8_t *used, uint8_t layers, int zone)
{
    switch (action[0]) {
    case ACTION_BUTTON:
        return action[1] < 14;
    case ACTION_KEY:
        return action[1] != UINT8_MAX || action[2] != 0;
    case ACTION_MOUSE:
        return action[1] < 8;
    case ACTION_TURBO: {
        if (action[1] >= 14)
            return 0;
        uint16_t interval = read_u16(action + 2);
        return interval && interval <= UINT16_MAX / 10;
    }
    case ACTION_SHIFT:
    case ACTION_LAYER:
        return !zone && action[1] < layers;
    case ACTION_MACRO:
        used[action[1] >> 3] |= 1u << (action[1] & 7);
        return 1;
    case ACTION_MEDIA:
    case ACTION_MOVE:
    case ACTION_SCROLL:
    case ACTION_LEFT_STICK:
    case ACTION_RIGHT_STICK:
    case ACTION_LEFT_TRIGGER:
    case ACTION_RIGHT_TRIGGER:
    case ACTION_MOTION:
        return 1;
    default:
        return 0;
    }
}

/* Version 10 validates the complete set of references in each layer before
 * loading any bindings. Macro IDs are bytes, including sparse IDs above 15. */
int validate_actions(const uint8_t *data, uint32_t size)
{
    if (size < XMUL_LAYERS || data[8] != 1 ||
        !data[XMUL_GLOBAL] || data[XMUL_GLOBAL] > 4)
        return 0;

    /* Wire steps have one event byte, an action and a 16-bit timestamp. */
    const unsigned step_bytes = sizeof(Action) + 3;
    uint8_t layers = data[XMUL_GLOBAL];
    uint32_t pos = XMUL_LAYERS;
    for (uint8_t layer_id = 0; layer_id < layers; ++layer_id) {
        uint8_t defined[32] = {0};
        uint8_t used[32] = {0};

        if (size - pos < XMUL_LAYER || data[pos] != layer_id)
            return 0;
        uint16_t activators = read_u16(data + pos + 2);
        uint16_t macros = read_u16(data + pos + 4);
        if (activators > XMUL_MAX_ACTIVATORS || macros > 16)
            return 0;
        pos += XMUL_LAYER;

        for (uint16_t i = 0; i < activators; ++i) {
            if (size - pos < XMUL_ACTIVATOR || data[pos] >= KEY_COUNT)
                return 0;
            uint8_t count = data[pos + 1];
            if (!count || count > 5)
                return 0;
            uint32_t offset = pos + XMUL_ACTIVATOR;
            if (count * sizeof(BindingAction) > size - offset)
                return 0;

            /* The event precedes each action. Keep the cursor as an address
             * because its last increment can pass the end of a truncated buffer. */
            uintptr_t cursor = (uintptr_t)(data + offset + 1);
            uint32_t end = offset + count * sizeof(BindingAction);
            for (; offset != end; offset += sizeof(BindingAction)) {
                const uint8_t *action = (const uint8_t *)cursor;
                if (action[-1] > ON_TOGGLE || !validate_action(action, used, layers, 0))
                    goto invalid_action;
                cursor += sizeof(BindingAction);
            }
            pos = offset;
        }

        for (uint16_t i = 0; i < macros; ++i) {
            if (size - pos < XMUL_MACRO)
                return 0;
            uint8_t id = data[pos];
            uint8_t count = data[pos + 4];
            if ((defined[id >> 3] & (1u << (id & 7))) || data[pos + 1] > 3 || count > 32)
                return 0;
            defined[id >> 3] |= 1u << (id & 7);
            pos += XMUL_MACRO;
            if (size - pos < count * step_bytes)
                return 0;

            uint16_t previous = 0;
            for (unsigned j = 0; j < count; ++j) {
                if (data[pos] > 1 || !validate_action(data + pos + 1, used, layers, 0))
                    goto invalid_action;
                uint16_t time = read_u16(data + pos + 5);
                if (time < previous)
                    return 0;
                previous = time;

                uint8_t type = data[pos + 1];
                if (type == ACTION_MACRO || type == ACTION_TURBO ||
                    type == ACTION_SHIFT || type == ACTION_LAYER)
                    goto invalid_action;
                pos += step_bytes;
            }
        }

        for (uint8_t axis = 0; axis < 4; ++axis) {
            if (pos >= size || data[pos] > 1)
                return 0;
            uint8_t enabled = data[pos++];
            if (!__builtin_expect(enabled, 0))
                continue;

            uint8_t count, slots;
            unsigned stride;
            unsigned remaining = size - pos;
            _Bool stick = axis >= 2;
            switch (axis) {
            default: {
                /* Sticks reserve all eight zones even when only one is used. */
                if (remaining < 2)
                    return 0;
                uint8_t mode = data[pos++];
                count = data[pos++];
                if (mode > 2)
                    return 0;
                if (!count || count > 8)
                    return 0;
                slots = 8;
                stride = sizeof(StickZone);
            }
            check_zones: {
                unsigned bytes = slots * stride;
                if (size - pos < bytes)
                    return 0;
                uint8_t j = 0;
                do {
                    const uint8_t *zone = data + pos + j * stride;
                    if (zone[0] >= zone[1] || (stick && zone[2] >= 8) ||
                        !validate_action(zone + (stick ? 3 : 2), used, layers, 1))
                        goto invalid_action;
                } while (++j < count);
                pos += bytes;
                break;
            }
            case 0:  /* Left and right triggers use only the declared slots. */
            case 1:
                if (!remaining)
                    return 0;
                count = data[pos++];
                if (!count || count > 4)
                    return 0;
                slots = count;
                stride = sizeof(TriggerZone);
                goto check_zones;
            }
        }

        for (uint8_t i = 0; i < sizeof used; ++i)
            if (used[i] & (uint8_t)~defined[i])
                goto invalid_action;
    }
    return pos < size;

invalid_action:
    return 0;
}
