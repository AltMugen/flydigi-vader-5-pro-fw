#ifndef MAIN_HAPTICS_CHANNELS_H
#define MAIN_HAPTICS_CHANNELS_H

#include "haptics/player.h"
#include "haptics/profile.h"
#include "base/side.h"
#include <stdbool.h>

/* What each of the four motors plays: a mode and its parameters for the two
 * triggers and the two grips, loaded from the profile or set by a host. */

/* A command's channel byte: a Side, or both, and HAPTIC_GRIP for the grip
 * motors. */
enum { HAPTIC_LEFT, HAPTIC_RIGHT, HAPTIC_BOTH, HAPTIC_GRIP = 0x10 };

/* Why an effect was not taken. The functions that give one return int,
 * because a PlayerStatus of player_select() is passed on among them, and the
 * host's trace prints the number. */
typedef enum {
    HAPTIC_OK = 0,
    HAPTIC_BAD_CHANNEL = -1, /* no such motor, or no command to read one from */
    HAPTIC_BAD_MODE = -2,    /* the channel has no such mode, or it cannot be an override */
    HAPTIC_TOO_SHORT = -3,   /* the mode needs more parameter bytes than came */
    HAPTIC_UNAVAILABLE = -4, /* no grip stream in this build, or no such storage area */
    HAPTIC_NOT_STORED = -5   /* a mode a profile cannot keep */
} HapticError;

typedef enum { GRIP_OFF, GRIP_WAVE, GRIP_STREAM } GripMode;

typedef enum {
    TRIGGER_OFF,
    TRIGGER_PROGRAM,
    TRIGGER_WAVE,
    TRIGGER_STREAM,
    TRIGGER_EFFECT,
} TriggerMode;

enum { GRIP_MODES = GRIP_STREAM + 1, TRIGGER_MODES = TRIGGER_EFFECT + 1 };

typedef struct {
    TriggerMode mode;
    union {
        TriggerProgram program;
        uint8_t parameters[4];
        struct {
            uint8_t start, gain, threshold, flags;
        };
    };
} TriggerChannel;

typedef struct {
    GripMode mode;
    uint8_t gain, flags;
} GripChannel;

typedef struct {
    /* What plays now. set_effect() writes them. */
    TriggerChannel trigger[SIDES];
    GripChannel grip[SIDES];
    /* What a host set with override_effect(), in the shape of a profile, and
     * the sides that play it instead of the profile. */
    HapticProfile overrides;
    bool custom_trigger[SIDES], custom_grip[SIDES];
    /* Kept from the factory image, unused: always false, so the grips never
     * take GRIP_STREAM and the branches that read it do not run. */
    bool grip_stream;
} ChannelState;

/* A command's channel byte taken apart. */
typedef struct {
    bool grip;         /* the grip motors, otherwise the triggers */
    Side sides[SIDES]; /* one side twice, or both, the left first */
    uint8_t count;     /* how many of sides are meant */
} Target;

/* False when the byte names no channel. The target is filled in either way:
 * an unknown group reads as the triggers and an unknown side as both, which
 * is what a profile edit has always taken such a byte to mean. */
bool parse_channel(uint8_t channel, Target *target);

/* HAPTIC_BAD_MODE when the group has no such mode, HAPTIC_TOO_SHORT when the
 * mode reads more parameter bytes than length. */
int check_parameters(bool grip, uint8_t mode, uint8_t length);

/* Every channel plays its start-up mode and no override is set. */
void channels_init(void);
void load_grip(Side side, const HapticProfile *profile);
void load_trigger(Side side, const HapticProfile *profile);
int set_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size);
int override_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size);
TriggerMode trigger_mode(Side side);
GripMode grip_mode(Side side);
uint32_t trigger_threshold(Side side);
bool has_grip_stream(void);
/* The overrides a host has set, in the shape of a profile. */
const HapticProfile *haptic_overrides(void);

#endif
