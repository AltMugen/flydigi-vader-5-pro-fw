#ifndef MAIN_MAPPING_PAD_KEYS_H
#define MAIN_MAPPING_PAD_KEYS_H

/* The keys a mapping can bind, in the order XMUL numbers them. An output
 * button action names one of the first GAMEPAD_KEYS; the triggers are keys
 * once they pass their threshold. */
enum {
    PAD_A,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_LB,
    PAD_RB,
    PAD_SELECT,
    PAD_START,
    PAD_LS,
    PAD_RS,
    PAD_DPAD_UP,
    PAD_DPAD_DOWN,
    PAD_DPAD_LEFT,
    PAD_DPAD_RIGHT,
    PAD_C,
    PAD_Z,
    PAD_M1,
    PAD_M2,
    PAD_M3,
    PAD_M4,
    PAD_M5,
    PAD_M6,
    PAD_LT,
    PAD_RT,
    KEY_COUNT,
    GAMEPAD_KEYS = PAD_C,
    DIGITAL_KEYS = PAD_LT
};

#endif
