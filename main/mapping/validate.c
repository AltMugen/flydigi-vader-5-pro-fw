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
