#include "lighting.h"

#include <stddef.h>
#include <string.h>

enum {
    PERCENT_SCALE = 100,
    Q16_ONE = 65536,
    MASK_FULL = 255,
    CONFIG_MAGIC_SIZE = 4,
    CONFIG_HEADER_SIZE = 9,
    CONFIG_V1_PAYLOAD = 94,
    CONFIG_V2_PAYLOAD = 128,
    REACTION_MAGIC_SIZE = 4,
    REACTION_HEADER_SIZE = 9,
    REACTION_SLOT_SIZE = 11,
    REACTION_PAYLOAD_SIZE = LIGHTING_REACTION_SLOTS * REACTION_SLOT_SIZE,
};

static const uint8_t config_magic[CONFIG_MAGIC_SIZE] = {'L', 'T', 'C', 'F'};
static const uint8_t reactions_magic[REACTION_MAGIC_SIZE] = {'L', 'T', 'R', 'X'};

static uint8_t clamp_brightness(uint8_t brightness)
{
    return brightness > PERCENT_SCALE ? PERCENT_SCALE : brightness;
}

static uint8_t scale_percent(uint8_t value, uint8_t percent)
{
    return (uint8_t)((uint32_t)value * clamp_brightness(percent) / PERCENT_SCALE);
}

static uint8_t scale_mask(uint8_t value, uint8_t mask)
{
    return (uint8_t)((uint32_t)value * mask / MASK_FULL);
}

static LightingColor scale_color_percent(LightingColor color, uint8_t percent)
{
    return (LightingColor){
        .red = scale_percent(color.red, percent),
        .green = scale_percent(color.green, percent),
        .blue = scale_percent(color.blue, percent),
    };
}

LightingStatus lighting_config_validate(const LightingConfig *config)
{
    if (!config)
        return LIGHTING_ERR_ARGUMENT;
    if (config->axis > 2)
        return LIGHTING_ERR_CONFIG;
    if (config->direction != 1 && config->direction != -1)
        return LIGHTING_ERR_CONFIG;
    if (!config->range_counts || !config->width_q8 || !config->refresh_ms)
        return LIGHTING_ERR_CONFIG;
    const LightingChargeConfig *charge = &config->charge;
    if (charge->mode > LIGHTING_CHARGE_BACKGROUND || charge->layout > LIGHTING_CHARGE_CENTER)
        return LIGHTING_ERR_CONFIG;
    if ((charge->mode == LIGHTING_CHARGE_EVENT || charge->mode == LIGHTING_CHARGE_COMBO) &&
        !charge->event_duration_ms)
        return LIGHTING_ERR_CONFIG;
    if (charge->direction != 1 && charge->direction != -1)
        return LIGHTING_ERR_CONFIG;
    if (!charge->band_count || charge->band_count > LIGHTING_CHARGE_BANDS)
        return LIGHTING_ERR_CONFIG;
    for (uint8_t i = 1; i < charge->band_count; ++i) {
        if (charge->band_mv[i] <= charge->band_mv[i - 1])
            return LIGHTING_ERR_CONFIG;
    }
    if (charge->empty_mv >= charge->full_mv)
        return LIGHTING_ERR_CONFIG;
    return LIGHTING_OK;
}

void lighting_config_default(LightingConfig *config)
{
    if (!config)
        return;
    memset(config, 0, sizeof *config);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config->mask[i] = MASK_FULL;
    config->axis = 0;
    config->direction = -1;
    config->center_counts = 0;
    config->range_counts = 4096;
    config->smoothing_ms = 100;
    config->width_q8 = LIGHTING_ONE_Q8;
    config->tail_q8 = 3 * LIGHTING_ONE_Q8;
    config->dot_color = (LightingColor){0, 160, 255};
    config->dot_brightness = 100;
    config->refresh_ms = 50;

    config->charge.mode = LIGHTING_CHARGE_ALWAYS;
    config->charge.layout = LIGHTING_CHARGE_STRIP;
    config->charge.event_duration_ms = 3000;
    config->charge.brightness = 100;
    config->charge.empty_mv = 3200;
    config->charge.full_mv = 3800;
    config->charge.direction = 1;
    config->charge.band_count = 3;
    config->charge.band_mv[0] = 0;
    config->charge.band_mv[1] = 3375;
    config->charge.band_mv[2] = 3723;
    config->charge.band_colors[0] = (LightingColor){255, 32, 0};
    config->charge.band_colors[1] = (LightingColor){255, 160, 0};
    config->charge.band_colors[2] = (LightingColor){0, 220, 80};
}

static void put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint8_t *put_color(uint8_t *p, LightingColor color)
{
    *p++ = color.red;
    *p++ = color.green;
    *p++ = color.blue;
    return p;
}

static const uint8_t *get_color(const uint8_t *p, LightingColor *color)
{
    color->red = *p++;
    color->green = *p++;
    color->blue = *p++;
    return p;
}

static uint16_t crc16(const uint8_t *data, size_t size)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = crc & 0x8000 ? (uint16_t)(crc << 1) ^ 0x1021 : (uint16_t)(crc << 1);
    }
    return crc;
}

size_t lighting_config_encoded_size(void)
{
    return CONFIG_HEADER_SIZE + CONFIG_V2_PAYLOAD;
}

static void encode_config_payload(const LightingConfig *config, uint8_t *p)
{
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        p = put_color(p, config->background[i]);
    *p++ = config->axis;
    *p++ = (uint8_t)config->direction;
    put_u32(p, (uint32_t)config->center_counts);
    p += 4;
    put_u32(p, config->range_counts);
    p += 4;
    put_u32(p, config->smoothing_ms);
    p += 4;
    put_u16(p, config->width_q8);
    p += 2;
    put_u16(p, config->tail_q8);
    p += 2;
    p = put_color(p, config->dot_color);
    *p++ = config->dot_brightness;
    memcpy(p, config->mask, LIGHTING_LED_COUNT);
    p += LIGHTING_LED_COUNT;

    const LightingChargeConfig *charge = &config->charge;
    *p++ = (uint8_t)charge->mode;
    *p++ = (uint8_t)charge->layout;
    put_u32(p, charge->event_duration_ms);
    p += 4;
    *p++ = charge->brightness;
    put_u16(p, charge->empty_mv);
    p += 2;
    put_u16(p, charge->full_mv);
    p += 2;
    *p++ = charge->band_count;
    for (uint8_t i = 0; i < LIGHTING_CHARGE_BANDS; ++i) {
        put_u16(p, charge->band_mv[i]);
        p += 2;
        p = put_color(p, charge->band_colors[i]);
    }
    put_u16(p, config->refresh_ms);
    p += 2;
    *p++ = (uint8_t)charge->direction;
    *p++ = charge->has_background ? 1 : 0;
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        p = put_color(p, charge->background[i]);
}

static LightingStatus decode_common(const uint8_t *p, uint8_t version, LightingConfig *config)
{
    LightingConfig decoded;
    lighting_config_default(&decoded);
    /* New fields keep defaults from lighting_config_default for v1. */
    uint8_t gyro[62];
    memcpy(gyro, p, sizeof gyro);
    const uint8_t *g = gyro;
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        g = get_color(g, &decoded.background[i]);
    decoded.axis = *g++;
    decoded.direction = (int8_t)*g++;
    decoded.center_counts = (int32_t)get_u32(g);
    g += 4;
    decoded.range_counts = get_u32(g);
    g += 4;
    decoded.smoothing_ms = get_u32(g);
    g += 4;
    decoded.width_q8 = get_u16(g);
    g += 2;
    decoded.tail_q8 = get_u16(g);
    g += 2;
    g = get_color(g, &decoded.dot_color);
    decoded.dot_brightness = *g++;
    memcpy(decoded.mask, g, LIGHTING_LED_COUNT);

    const uint8_t *c = p + sizeof gyro;
    LightingChargeConfig *charge = &decoded.charge;
    charge->mode = (LightingChargeMode)*c++;
    charge->layout = (LightingChargeLayout)*c++;
    charge->event_duration_ms = get_u32(c);
    c += 4;
    charge->brightness = *c++;
    charge->empty_mv = get_u16(c);
    c += 2;
    charge->full_mv = get_u16(c);
    c += 2;
    charge->band_count = *c++;
    for (uint8_t i = 0; i < LIGHTING_CHARGE_BANDS; ++i) {
        charge->band_mv[i] = get_u16(c);
        c += 2;
        c = get_color(c, &charge->band_colors[i]);
    }
    if (version >= 2) {
        decoded.refresh_ms = get_u16(c);
        c += 2;
        charge->direction = (int8_t)*c++;
        charge->has_background = *c++ != 0;
        for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
            c = get_color(c, &charge->background[i]);
    } else {
        charge->direction = 1;
        if (charge->mode > LIGHTING_CHARGE_EVENT)
            return LIGHTING_ERR_CONFIG;
    }
    LightingStatus status = lighting_config_validate(&decoded);
    if (status != LIGHTING_OK)
        return status;
    *config = decoded;
    return LIGHTING_OK;
}

LightingStatus lighting_config_encode(const LightingConfig *config, uint8_t *out, size_t capacity,
                                      size_t *length)
{
    if (!config || !out || !length)
        return LIGHTING_ERR_ARGUMENT;
    *length = 0;
    LightingStatus status = lighting_config_validate(config);
    if (status != LIGHTING_OK)
        return status;
    const size_t total = lighting_config_encoded_size();
    if (capacity < total)
        return LIGHTING_ERR_ARGUMENT;
    memcpy(out, config_magic, CONFIG_MAGIC_SIZE);
    out[4] = LIGHTING_CONFIG_VERSION;
    put_u16(out + 5, CONFIG_V2_PAYLOAD);
    uint8_t *payload = out + CONFIG_HEADER_SIZE;
    encode_config_payload(config, payload);
    put_u16(out + 7, crc16(payload, CONFIG_V2_PAYLOAD));
    *length = total;
    return LIGHTING_OK;
}

LightingStatus lighting_config_decode(const uint8_t *data, size_t length, LightingConfig *config)
{
    if (!data || !config)
        return LIGHTING_ERR_ARGUMENT;
    if (length < CONFIG_HEADER_SIZE || memcmp(data, config_magic, CONFIG_MAGIC_SIZE) != 0)
        return LIGHTING_ERR_FORMAT;
    uint8_t version = data[4];
    if (version != 1 && version != 2)
        return LIGHTING_ERR_VERSION;
    size_t payload_size = version == 1 ? CONFIG_V1_PAYLOAD : CONFIG_V2_PAYLOAD;
    if (get_u16(data + 5) != payload_size || length != CONFIG_HEADER_SIZE + payload_size)
        return LIGHTING_ERR_FORMAT;
    const uint8_t *payload = data + CONFIG_HEADER_SIZE;
    if (get_u16(data + 7) != crc16(payload, payload_size))
        return LIGHTING_ERR_FORMAT;
    LightingConfig decoded;
    LightingStatus status = decode_common(payload, version, &decoded);
    if (status != LIGHTING_OK)
        return status;
    *config = decoded;
    return LIGHTING_OK;
}

void lighting_reactions_default(LightingReactions *reactions)
{
    if (reactions)
        memset(reactions, 0, sizeof *reactions);
}

LightingStatus lighting_reactions_validate(const LightingReactions *reactions)
{
    if (!reactions)
        return LIGHTING_ERR_ARGUMENT;
    for (uint8_t i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        const LightingReaction *slot = &reactions->slots[i];
        if (slot->kind > LIGHTING_SHOW_BATTERY || slot->brightness > PERCENT_SCALE)
            return LIGHTING_ERR_CONFIG;
        if ((slot->kind == LIGHTING_TRIGGER_BAR || slot->kind == LIGHTING_TRIGGER_TINT) &&
            (slot->button_mask & ~((1u << 12) | (1u << 13))))
            return LIGHTING_ERR_CONFIG;
        if (slot->kind != LIGHTING_REACTION_OFF && (!slot->button_mask || !slot->duration_ms))
            return LIGHTING_ERR_CONFIG;
    }
    return LIGHTING_OK;
}

size_t lighting_reactions_encoded_size(void)
{
    return REACTION_HEADER_SIZE + REACTION_PAYLOAD_SIZE;
}

LightingStatus lighting_reactions_encode(const LightingReactions *reactions, uint8_t *out,
                                         size_t capacity, size_t *length)
{
    if (!reactions || !out || !length)
        return LIGHTING_ERR_ARGUMENT;
    *length = 0;
    LightingStatus status = lighting_reactions_validate(reactions);
    if (status != LIGHTING_OK)
        return status;
    const size_t total = lighting_reactions_encoded_size();
    if (capacity < total)
        return LIGHTING_ERR_ARGUMENT;
    memcpy(out, reactions_magic, REACTION_MAGIC_SIZE);
    out[4] = LIGHTING_REACTIONS_VERSION;
    put_u16(out + 5, REACTION_PAYLOAD_SIZE);
    uint8_t *p = out + REACTION_HEADER_SIZE;
    for (uint8_t i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        const LightingReaction *slot = &reactions->slots[i];
        *p++ = slot->kind;
        put_u32(p, slot->button_mask);
        p += 4;
        p = put_color(p, slot->color);
        *p++ = slot->brightness;
        put_u16(p, slot->duration_ms);
        p += 2;
    }
    put_u16(out + 7, crc16(out + REACTION_HEADER_SIZE, REACTION_PAYLOAD_SIZE));
    *length = total;
    return LIGHTING_OK;
}

LightingStatus lighting_reactions_decode(const uint8_t *data, size_t length,
                                         LightingReactions *reactions)
{
    if (!data || !reactions)
        return LIGHTING_ERR_ARGUMENT;
    if (length < REACTION_HEADER_SIZE || memcmp(data, reactions_magic, REACTION_MAGIC_SIZE) != 0)
        return LIGHTING_ERR_FORMAT;
    if (data[4] != LIGHTING_REACTIONS_VERSION)
        return LIGHTING_ERR_VERSION;
    if (get_u16(data + 5) != REACTION_PAYLOAD_SIZE ||
        length != REACTION_HEADER_SIZE + REACTION_PAYLOAD_SIZE)
        return LIGHTING_ERR_FORMAT;
    const uint8_t *payload = data + REACTION_HEADER_SIZE;
    if (get_u16(data + 7) != crc16(payload, REACTION_PAYLOAD_SIZE))
        return LIGHTING_ERR_FORMAT;
    LightingReactions decoded;
    lighting_reactions_default(&decoded);
    const uint8_t *p = payload;
    for (uint8_t i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        LightingReaction *slot = &decoded.slots[i];
        slot->kind = *p++;
        slot->button_mask = get_u32(p);
        p += 4;
        p = get_color(p, &slot->color);
        slot->brightness = *p++;
        slot->duration_ms = get_u16(p);
        p += 2;
    }
    LightingStatus status = lighting_reactions_validate(&decoded);
    if (status != LIGHTING_OK)
        return status;
    *reactions = decoded;
    return LIGHTING_OK;
}

void lighting_init(LightingState *state)
{
    if (!state)
        return;
    memset(state, 0, sizeof *state);
    state->position_q16 = LIGHTING_CENTER_Q16;
}

void lighting_charge_event(LightingState *state, const LightingConfig *config)
{
    if (!state || !config)
        return;
    if (config->charge.mode == LIGHTING_CHARGE_EVENT)
        state->charge_remaining_ms = config->charge.event_duration_ms;
    else if (config->charge.mode == LIGHTING_CHARGE_COMBO)
        state->charge_requested = true;
}

static int32_t target_position_q16(const LightingConfig *config, const LightingInput *input)
{
    if (!input->imu_valid)
        return LIGHTING_CENTER_Q16;

    int64_t centered = (int64_t)input->accel[config->axis] - (int64_t)config->center_counts;
    int64_t value = config->direction < 0 ? -centered : centered;
    int64_t range = (int64_t)config->range_counts;
    const int64_t last = (int64_t)(LIGHTING_LED_COUNT - 1) * Q16_ONE;
    if (value <= -range)
        return 0;
    if (value >= range)
        return (int32_t)last;

    uint64_t shifted = (uint64_t)(value + range);
    uint64_t span = (uint64_t)range * 2u;
    uint64_t fraction_q16 = (shifted * Q16_ONE + span / 2u) / span;
    return (int32_t)(fraction_q16 * (LIGHTING_LED_COUNT - 1));
}

static void smooth_position(LightingState *state, int32_t target, uint32_t elapsed_ms,
                            uint32_t smoothing_ms)
{
    if (!smoothing_ms) {
        state->position_q16 = target;
        return;
    }
    int64_t difference = (int64_t)target - state->position_q16;
    if (!difference || !elapsed_ms)
        return;

    int64_t denominator = (int64_t)smoothing_ms + elapsed_ms;
    int64_t step = difference * (int64_t)elapsed_ms / denominator;
    /* Keep small corrections moving instead of stalling one count short. */
    if (!step)
        step = difference > 0 ? 1 : -1;
    state->position_q16 += (int32_t)step;
}

static uint32_t channel_weight_q16(int32_t position_q16, uint8_t led, const LightingConfig *config)
{
    int64_t position = position_q16;
    int64_t center = (int64_t)led * Q16_ONE;
    int64_t distance = position > center ? position - center : center - position;
    int64_t width = (int64_t)config->width_q8 << 8;

    uint32_t core = 0;
    if (distance < width)
        core = (uint32_t)(((width - distance) * Q16_ONE) / width);

    uint32_t tail = 0;
    int64_t tail_length = (int64_t)config->tail_q8 << 8;
    /* A fixed one-sided tail made opposite tilts look unequal. */
    if (distance < tail_length)
        tail = (uint32_t)(((tail_length - distance) * Q16_ONE) / tail_length);
    return core > tail ? core : tail;
}

static uint8_t dot_component(uint8_t component, uint8_t brightness, uint32_t weight_q16)
{
    uint64_t scaled = (uint64_t)component * clamp_brightness(brightness) * weight_q16;
    return (uint8_t)(scaled / ((uint64_t)PERCENT_SCALE * Q16_ONE));
}

static uint8_t add_saturated(uint8_t base, uint8_t overlay)
{
    uint16_t sum = (uint16_t)base + overlay;
    return sum > UINT8_MAX ? UINT8_MAX : (uint8_t)sum;
}

static LightingColor chosen_charge_color(const LightingChargeConfig *charge,
                                         const LightingInput *input)
{
    uint8_t band = 0;
    if (input->battery_valid) {
        for (uint8_t i = 1; i < charge->band_count; ++i) {
            if (input->battery_mv >= charge->band_mv[i])
                band = i;
        }
    }
    return scale_color_percent(charge->band_colors[band], charge->brightness);
}

static uint8_t charge_lit_count(const LightingChargeConfig *charge, const LightingInput *input)
{
    if (!input->battery_valid || input->battery_mv <= charge->empty_mv)
        return 0;
    if (input->battery_mv >= charge->full_mv)
        return LIGHTING_LED_COUNT;
    uint32_t span = (uint32_t)charge->full_mv - charge->empty_mv;
    uint32_t delta = (uint32_t)input->battery_mv - charge->empty_mv;
    uint32_t lit = (delta * LIGHTING_LED_COUNT + span - 1u) / span;
    return lit > LIGHTING_LED_COUNT ? LIGHTING_LED_COUNT : (uint8_t)lit;
}

static bool charge_active(LightingState *state, const LightingConfig *config,
                          const LightingInput *input)
{
    bool rising = input->charging && !state->previous_charging;
    bool requested = state->charge_requested;
    state->charge_requested = false;
    state->previous_charging = input->charging;

    switch (config->charge.mode) {
        case LIGHTING_CHARGE_ALWAYS:
            return input->charging;
        case LIGHTING_CHARGE_EVENT:
            if (rising || requested)
                state->charge_remaining_ms = config->charge.event_duration_ms;
            return state->charge_remaining_ms > 0;
        case LIGHTING_CHARGE_COMBO:
            if ((rising || requested) && input->charging)
                state->charge_remaining_ms = config->charge.event_duration_ms;
            return state->charge_remaining_ms > 0;
        case LIGHTING_CHARGE_OFF:
        default:
            return false;
    }
}

static uint8_t blend_channel(uint8_t base, uint8_t color, uint32_t alpha)
{
    return (uint8_t)((base * (Q16_ONE - alpha) + color * alpha) / Q16_ONE);
}

static LightingColor blend(LightingColor base, LightingColor color, uint32_t weight,
                           uint8_t brightness)
{
    uint32_t alpha = weight * clamp_brightness(brightness) / PERCENT_SCALE;
    return (LightingColor){blend_channel(base.red, color.red, alpha),
                           blend_channel(base.green, color.green, alpha),
                           blend_channel(base.blue, color.blue, alpha)};
}

static void render_charge(const LightingConfig *config, const LightingInput *input,
                          LightingFrame *frame)
{
    const LightingChargeConfig *charge = &config->charge;
    LightingColor color = chosen_charge_color(charge, input);
    uint8_t lit = charge_lit_count(charge, input);
    for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
        LightingColor base = charge->has_background ? charge->background[i] : frame->leds[i];
        unsigned position = charge->direction > 0 ? i : LIGHTING_LED_COUNT - 1 - i;
        if (charge->layout == LIGHTING_CHARGE_CENTER) {
            unsigned half = LIGHTING_LED_COUNT / 2;
            unsigned pair = i < half ? half - 1 - i : i - half;
            if (charge->direction < 0)
                pair = half - 1 - pair;
            unsigned start = 2 * pair;
            frame->leds[i] = lit <= start       ? base
                             : lit == start + 1 ? blend(base, color, Q16_ONE / 2, 100)
                                                : color;
        } else {
            frame->leds[i] = charge->layout == LIGHTING_CHARGE_ALL || position < lit ? color : base;
        }
    }
}

static void render_triggers(const LightingReaction *slot, const LightingInput *input,
                            LightingFrame *frame)
{
    const unsigned half = LIGHTING_LED_COUNT / 2;
    for (unsigned side = 0; side < 2; ++side) {
        if (!(slot->button_mask & (1u << (12 + side))))
            continue;
        unsigned level = side ? input->rt : input->lt;
        for (unsigned j = 0; j < half; ++j) {
            unsigned i = side ? LIGHTING_LED_COUNT - 1 - j : j;
            unsigned alpha = level;
            if (slot->kind == LIGHTING_TRIGGER_BAR) {
                unsigned start = 255 * j;
                unsigned fill = level * half;
                alpha = fill <= start ? 0 : fill - start;
                if (alpha > 255)
                    alpha = 255;
            }
            frame->leds[i] =
                blend(frame->leds[i], slot->color, alpha * Q16_ONE / 255, slot->brightness);
        }
    }
}

static uint32_t smooth_envelope_q16(uint32_t elapsed_ms, uint16_t duration_ms)
{
    if (!duration_ms || elapsed_ms >= duration_ms)
        return 0;
    uint64_t t = (uint64_t)elapsed_ms * 256u / duration_ms;
    if (t < 64u)
        return (uint32_t)(t * 4u * Q16_ONE / 256u);
    return (uint32_t)(((256u - t) * Q16_ONE + 96u) / 192u);
}

static uint32_t wave_intensity_q16(uint8_t led, LightingReactionKind kind, uint32_t elapsed_ms,
                                   uint16_t duration_ms)
{
    if (!duration_ms || elapsed_ms >= duration_ms)
        return 0;
    uint64_t progress = (uint64_t)elapsed_ms * Q16_ONE / duration_ms;
    uint32_t distance;
    if (kind == LIGHTING_REACTION_WAVE_EDGE) {
        distance = (uint32_t)led * Q16_ONE / (LIGHTING_LED_COUNT - 1);
    } else {
        unsigned doubled = led * 2u > (LIGHTING_LED_COUNT - 1)
                               ? led * 2u - (LIGHTING_LED_COUNT - 1)
                               : (LIGHTING_LED_COUNT - 1) - led * 2u;
        distance = (uint32_t)(doubled * Q16_ONE / (LIGHTING_LED_COUNT - 1));
    }
    /* The wavefront reaches the far edge at 70% of the duration and each LED
     * then fades over the remaining 30%. */
    const uint32_t travel = 45875u;
    uint32_t delay = (uint32_t)((uint64_t)distance * travel / Q16_ONE);
    if (progress <= delay)
        return 0;
    uint32_t local = (uint32_t)progress - delay;
    const uint32_t pulse = Q16_ONE - travel;
    if (local >= pulse)
        return 0;
    const uint32_t half = pulse / 2u;
    uint32_t weight = local < half ? local : pulse - local;
    return (uint32_t)((uint64_t)weight * Q16_ONE / half);
}

static void apply_reactions(const LightingConfig *config, LightingState *state,
                            const LightingReactions *reactions, const LightingInput *input,
                            uint32_t elapsed_ms, LightingFrame *frame)
{
    bool show_battery = false;
    uint32_t pressed = 0;
    if (!state->buttons_seen) {
        state->buttons_seen = true;
        state->previous_buttons = input->buttons;
    } else {
        pressed = input->buttons & ~state->previous_buttons;
        state->previous_buttons = input->buttons;
    }
    for (uint8_t i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        const LightingReaction *slot = &reactions->slots[i];
        if (slot->kind == LIGHTING_REACTION_OFF) {
            state->reaction_active[i] = 0;
            continue;
        }
        if (slot->kind == LIGHTING_TRIGGER_BAR || slot->kind == LIGHTING_TRIGGER_TINT) {
            render_triggers(slot, input, frame);
            continue;
        }
        if (pressed & slot->button_mask) {
            state->reaction_active[i] = 1;
            state->reaction_elapsed_ms[i] = 0;
        }
        if (!state->reaction_active[i])
            continue;
        uint32_t next = state->reaction_elapsed_ms[i] + elapsed_ms;
        if (next < state->reaction_elapsed_ms[i] || next >= slot->duration_ms) {
            state->reaction_active[i] = 0;
            continue;
        }
        state->reaction_elapsed_ms[i] = next;
        if (slot->kind == LIGHTING_SHOW_BATTERY) {
            show_battery = true;
            continue;
        }
        for (uint8_t led = 0; led < LIGHTING_LED_COUNT; ++led) {
            uint32_t weight;
            switch (slot->kind) {
                case LIGHTING_REACTION_SWITCH:
                    weight = Q16_ONE;
                    break;
                case LIGHTING_REACTION_SMOOTH:
                    weight = smooth_envelope_q16(next, slot->duration_ms);
                    break;
                case LIGHTING_REACTION_WAVE_EDGE:
                case LIGHTING_REACTION_WAVE_CENTER:
                    weight = wave_intensity_q16(led, (LightingReactionKind)slot->kind, next,
                                                slot->duration_ms);
                    break;
                default:
                    weight = 0;
                    break;
            }
            if (!weight)
                continue;
            LightingColor *target = &frame->leds[led];
            target->red = add_saturated(target->red,
                                        dot_component(slot->color.red, slot->brightness, weight));
            target->green = add_saturated(
                target->green, dot_component(slot->color.green, slot->brightness, weight));
            target->blue = add_saturated(target->blue,
                                         dot_component(slot->color.blue, slot->brightness, weight));
        }
    }
    if (show_battery && input->battery_valid) {
        memset(frame, 0, sizeof *frame);
        render_charge(config, input, frame);
    }
}

static LightingStatus update_frame(LightingState *state, const LightingConfig *config,
                                   const LightingReactions *reactions, const LightingInput *input,
                                   uint32_t elapsed_ms, LightingFrame *out, bool composite)
{
    if (!state || !config || !input || !out)
        return LIGHTING_ERR_ARGUMENT;
    LightingStatus status = lighting_config_validate(config);
    if (status != LIGHTING_OK)
        return status;
    if (composite && reactions && lighting_reactions_validate(reactions) != LIGHTING_OK)
        return LIGHTING_ERR_CONFIG;

    bool charging_now = charge_active(state, config, input);
    int32_t target = target_position_q16(config, input);
    smooth_position(state, target, elapsed_ms, config->smoothing_ms);
    const int32_t last = (int32_t)(LIGHTING_LED_COUNT - 1) * Q16_ONE;
    if (state->position_q16 < 0)
        state->position_q16 = 0;
    if (state->position_q16 > last)
        state->position_q16 = last;

    LightingFrame frame;
    memcpy(frame.leds, config->background, sizeof frame.leds);
    if (config->charge.mode == LIGHTING_CHARGE_BACKGROUND && input->battery_valid)
        render_charge(config, input, &frame);
    if (!charging_now || composite) {
        for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
            uint32_t weight = channel_weight_q16(state->position_q16, i, config);
            frame.leds[i] = blend(frame.leds[i], config->dot_color, weight, config->dot_brightness);
        }
    }
    if (charging_now)
        render_charge(config, input, &frame);
    if (composite && reactions)
        apply_reactions(config, state, reactions, input, elapsed_ms, &frame);

    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i) {
        frame.leds[i].red = scale_mask(frame.leds[i].red, config->mask[i]);
        frame.leds[i].green = scale_mask(frame.leds[i].green, config->mask[i]);
        frame.leds[i].blue = scale_mask(frame.leds[i].blue, config->mask[i]);
    }
    *out = frame;

    if ((config->charge.mode == LIGHTING_CHARGE_EVENT ||
         config->charge.mode == LIGHTING_CHARGE_COMBO) &&
        state->charge_remaining_ms) {
        if (elapsed_ms >= state->charge_remaining_ms)
            state->charge_remaining_ms = 0;
        else
            state->charge_remaining_ms -= elapsed_ms;
    }
    return LIGHTING_OK;
}

LightingStatus lighting_update(LightingState *state, const LightingConfig *config,
                               const LightingInput *input, uint32_t elapsed_ms, LightingFrame *out)
{
    return update_frame(state, config, NULL, input, elapsed_ms, out, false);
}

LightingStatus lighting_update_with_reactions(LightingState *state, const LightingConfig *config,
                                              const LightingReactions *reactions,
                                              const LightingInput *input, uint32_t elapsed_ms,
                                              LightingFrame *out)
{
    return update_frame(state, config, reactions, input, elapsed_ms, out, true);
}

static bool same_frame(const LightingFrame *a, const LightingFrame *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

void lighting_scheduler_init(LightingScheduler *scheduler)
{
    if (!scheduler)
        return;
    memset(scheduler, 0, sizeof *scheduler);
}

void lighting_scheduler_reset(LightingScheduler *scheduler)
{
    if (!scheduler)
        return;
    scheduler->valid = false;
    scheduler->elapsed_ms = 0;
}

bool lighting_scheduler_step(LightingScheduler *scheduler, const LightingConfig *config,
                             const LightingFrame *frame, uint32_t elapsed_ms, bool can_send)
{
    if (!scheduler || !config || !frame)
        return false;
    uint32_t limit = config->refresh_ms;
    if (limit < scheduler->minimum_ms)
        limit = scheduler->minimum_ms;
    uint32_t total = scheduler->elapsed_ms + elapsed_ms;
    if (total < scheduler->elapsed_ms || total >= limit)
        total = limit;
    scheduler->elapsed_ms = total;
    if (!can_send)
        return false;
    if (scheduler->valid && !scheduler->dirty && same_frame(frame, &scheduler->last))
        return false;
    if (!scheduler->valid)
        return true;
    return scheduler->elapsed_ms >= limit;
}

void lighting_scheduler_sent(LightingScheduler *scheduler, const LightingFrame *frame)
{
    if (!scheduler || !frame)
        return;
    scheduler->last = *frame;
    scheduler->dirty = false;
    scheduler->valid = true;
    scheduler->elapsed_ms = 0;
}
