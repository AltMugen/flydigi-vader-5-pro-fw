#ifndef MAIN_MAPPING_ACTION_H
#define MAIN_MAPPING_ACTION_H

#include <stdint.h>

enum {
    ACTION_BUTTON = 0,
    ACTION_KEY = 1,
    ACTION_MOUSE = 2,
    ACTION_MEDIA = 3,
    ACTION_TURBO = 10,
    ACTION_SHIFT = 20,
    ACTION_LAYER = 21,
    ACTION_MACRO = 30,
    ACTION_MOVE = 40,
    ACTION_SCROLL = 41,
    ACTION_LEFT_STICK = 42,
    ACTION_RIGHT_STICK = 43,
    ACTION_LEFT_TRIGGER = 44,
    ACTION_RIGHT_TRIGGER = 45,
    ACTION_MOTION = 46
};

typedef struct {
    uint8_t type;
    union {
        struct {
            uint8_t code, value, extra;
        };
        struct {
            uint8_t keycode, modifiers;
        };
        struct {
            int8_t x, y;
        };
        uint8_t target;
    };
} Action;

_Static_assert(sizeof(Action) == 4, "mapping action");

static inline uint16_t expand_trigger(uint8_t value)
{
    return value == UINT8_MAX ? 1023 : value << 2;
}

#endif
