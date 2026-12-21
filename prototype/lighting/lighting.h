#ifndef PROTOTYPE_LIGHTING_LIGHTING_H
#define PROTOTYPE_LIGHTING_LIGHTING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Isolated host prototype of the 10-channel lighting calculation. It has no
 * transport or storage code and is not linked into the default firmware. See
 * README.md for the production observations and model. */

enum {
    LIGHTING_LED_COUNT = 10,
    LIGHTING_CHARGE_BANDS = 4,
    LIGHTING_ONE_Q8 = 256,
    /* Position is a Q16 LED index. A strip of ten LEDs has midpoint 4.5. */
    LIGHTING_CENTER_Q16 = (LIGHTING_LED_COUNT - 1) * 32768,
    LIGHTING_CONFIG_VERSION = 2,
    LIGHTING_REACTION_SLOTS = 8,
    LIGHTING_REACTIONS_VERSION = 1,
};

typedef struct {
    uint8_t red, green, blue;
} LightingColor;

typedef enum {
    LIGHTING_OK = 0,
    LIGHTING_ERR_ARGUMENT,
    LIGHTING_ERR_CONFIG,
    LIGHTING_ERR_FORMAT,
    LIGHTING_ERR_VERSION,
} LightingStatus;

typedef enum {
    LIGHTING_CHARGE_OFF = 0,
    LIGHTING_CHARGE_ALWAYS,
    LIGHTING_CHARGE_EVENT,
    /* Temporary event that starts only when charging is also true. */
    LIGHTING_CHARGE_COMBO,
    LIGHTING_CHARGE_BACKGROUND,
} LightingChargeMode;

typedef enum {
    LIGHTING_CHARGE_STRIP = 0,
    LIGHTING_CHARGE_ALL,
    LIGHTING_CHARGE_CENTER,
} LightingChargeLayout;

typedef struct {
    LightingChargeMode mode;
    LightingChargeLayout layout;
    /* Temporary event duration; must be nonzero in EVENT and COMBO mode. */
    uint32_t event_duration_ms;
    /* 0..100 percent; values above 100 are treated as 100. */
    uint8_t brightness;
    /* Battery voltage range in millivolts, matching battery.c thresholds. */
    uint16_t empty_mv;
    uint16_t full_mv;
    /* Fill direction for the strip: +1 from channel 0, -1 from channel 9. */
    int8_t direction;
    /* Ascending lower bounds in millivolts. The colour of the highest band
     * whose threshold is not above the measured voltage is used. */
    uint8_t band_count;
    uint16_t band_mv[LIGHTING_CHARGE_BANDS];
    LightingColor band_colors[LIGHTING_CHARGE_BANDS];
    /* When false, unlit strip channels keep the base background. */
    bool has_background;
    LightingColor background[LIGHTING_LED_COUNT];
} LightingChargeConfig;

typedef struct {
    /* Arbitrary background for each of the ten RGB channels. */
    LightingColor background[LIGHTING_LED_COUNT];

    /* Accelerometer axis 0..2, direction +1 or -1, centre and half-range in
     * the controller's raw accel counts (1 g is 4096 counts). Production
     * tilt uses -accel[0], +accel[1] and +accel[2]; the default axis 0 with
     * direction -1 matches its X tilt. Smaller range_counts is more
     * sensitive. */
    uint8_t axis;
    int8_t direction;
    int32_t center_counts;
    uint32_t range_counts;

    /* First-order smoothing time constant in milliseconds; zero is immediate. */
    uint32_t smoothing_ms;

    /* Q8 LED units. width_q8 is the falloff radius from the dot centre;
     * 256 gives linear blending between neighbouring channels. tail_q8 is
     * the radius of the symmetric halo. */
    uint16_t width_q8;
    uint16_t tail_q8;

    LightingColor dot_color;
    /* 0..100 percent; values above 100 are treated as 100. */
    uint8_t dot_brightness;
    /* Per-channel output scale 0..255; 255 is full and 0 is off. */
    uint8_t mask[LIGHTING_LED_COUNT];
    /* Minimum interval between colour uploads while enabled, in milliseconds. */
    uint16_t refresh_ms;

    LightingChargeConfig charge;
} LightingConfig;

/* Button-triggered reaction layers. Slots mix additively over the base
 * (background + tilt) and charge overlay, so several simultaneous effects
 * combine with saturation instead of replacing each other. */
typedef enum {
    LIGHTING_REACTION_OFF = 0,
    LIGHTING_REACTION_SWITCH,      /* solid colour for the whole duration */
    LIGHTING_REACTION_SMOOTH,      /* smooth attack, then linear fade out */
    LIGHTING_REACTION_WAVE_EDGE,   /* wave travelling from channel 0 to 9 */
    LIGHTING_REACTION_WAVE_CENTER, /* wave travelling from the middle out */
    LIGHTING_TRIGGER_BAR,
    LIGHTING_TRIGGER_TINT,
    LIGHTING_SHOW_BATTERY,
} LightingReactionKind;

typedef struct {
    uint8_t kind;         /* LightingReactionKind */
    uint32_t button_mask; /* rising edge on any set bit triggers it */
    LightingColor color;
    uint8_t brightness; /* 0..100 percent */
    uint16_t duration_ms;
} LightingReaction;

typedef struct {
    LightingReaction slots[LIGHTING_REACTION_SLOTS];
} LightingReactions;

typedef struct {
    /* Position in Q16 LED index units, 0..(LIGHTING_LED_COUNT-1)*65536. */
    int32_t position_q16;
    uint32_t charge_remaining_ms;
    bool previous_charging;
    bool charge_requested;
    uint32_t previous_buttons;
    bool buttons_seen;
    uint8_t reaction_active[LIGHTING_REACTION_SLOTS];
    uint32_t reaction_elapsed_ms[LIGHTING_REACTION_SLOTS];
} LightingState;

typedef struct {
    /* Controller axes as reported by Controls.accel: signed raw counts,
     * 1 g = 4096. */
    int16_t accel[3];
    bool imu_valid;
    bool charging;
    /* Battery voltage in millivolts, matching Inputs.battery_mv. The
     * production DeviceStatus.percent field is bars 0..5, not a 0..100
     * percentage, so this interface uses millivolts instead. */
    uint16_t battery_mv;
    bool battery_valid;
    /* Controller buttons bitfield (Buttons.mask); rising edges trigger the
     * configured reaction slots. */
    uint32_t buttons;
    uint8_t lt, rt;
} LightingInput;

typedef struct {
    LightingColor leds[LIGHTING_LED_COUNT];
} LightingFrame;

/* Safe upload scheduling for the display transport. A frame is offered only
 * when the transport can accept it, it differs from the last queued frame and
 * refresh_ms has elapsed. */
typedef struct {
    LightingFrame last;
    uint32_t elapsed_ms;
    bool valid;
    uint16_t minimum_ms; /* optional transport floor, independent of stored refresh_ms */
    bool dirty;          /* retry a failed or superseded frame after cooldown */
} LightingScheduler;

void lighting_config_default(LightingConfig *config);
LightingStatus lighting_config_validate(const LightingConfig *config);

/* Versioned configuration blob. Version 1 blobs from the first prototype are
 * accepted and get defaults for the fields added in version 2. */
size_t lighting_config_encoded_size(void);
LightingStatus lighting_config_encode(const LightingConfig *config, uint8_t *out, size_t capacity,
                                      size_t *length);
LightingStatus lighting_config_decode(const uint8_t *data, size_t length, LightingConfig *config);

/* Resets the moving dot to the centre of the strip and clears charge events. */
void lighting_init(LightingState *state);

/* Starts a temporary charging display when charge.mode is EVENT or COMBO. */
void lighting_charge_event(LightingState *state, const LightingConfig *config);

/* Computes one frame from the current state. It touches no transport and
 * writes no persistent storage. Keeps the original replacement behaviour of
 * the charge overlay. */
LightingStatus lighting_update(LightingState *state, const LightingConfig *config,
                               const LightingInput *input, uint32_t elapsed_ms, LightingFrame *out);

/* Full compositing update: background + tilt, charge strip keeps the composed
 * base on unlit channels, and button reactions are added with saturation.
 * NULL reactions means no button layers. */
LightingStatus lighting_update_with_reactions(LightingState *state, const LightingConfig *config,
                                              const LightingReactions *reactions,
                                              const LightingInput *input, uint32_t elapsed_ms,
                                              LightingFrame *out);

void lighting_reactions_default(LightingReactions *reactions);
LightingStatus lighting_reactions_validate(const LightingReactions *reactions);
/* Versioned LTRX v1 blob: magic, version, payload size, CRC-16/CCITT, eight
 * fixed 11-byte reaction slots (kind, button mask u32 LE, RGB, brightness,
 * duration u16 LE). Total 97 bytes. */
size_t lighting_reactions_encoded_size(void);
LightingStatus lighting_reactions_encode(const LightingReactions *reactions, uint8_t *out,
                                         size_t capacity, size_t *length);
LightingStatus lighting_reactions_decode(const uint8_t *data, size_t length,
                                         LightingReactions *reactions);

void lighting_scheduler_init(LightingScheduler *scheduler);
void lighting_scheduler_reset(LightingScheduler *scheduler);
/* Advances the cooldown and says whether the caller should queue frame now. */
bool lighting_scheduler_step(LightingScheduler *scheduler, const LightingConfig *config,
                             const LightingFrame *frame, uint32_t elapsed_ms, bool can_send);
/* Call after the transport accepted the frame. */
void lighting_scheduler_sent(LightingScheduler *scheduler, const LightingFrame *frame);

#endif
