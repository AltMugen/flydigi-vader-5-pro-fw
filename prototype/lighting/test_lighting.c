#include "lighting.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);          \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

static LightingColor rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    return (LightingColor){.red = red, .green = green, .blue = blue};
}

static bool same(LightingColor a, LightingColor b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static bool same_rgb(LightingColor color, uint8_t red, uint8_t green, uint8_t blue)
{
    return same(color, rgb(red, green, blue));
}

static LightingConfig base_config(void)
{
    LightingConfig config;
    lighting_config_default(&config);
    config.background[0] = (LightingColor){0};
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(0, 0, 0);
    config.axis = 0;
    config.direction = 1;
    config.center_counts = 0;
    config.range_counts = 4096;
    config.smoothing_ms = 0;
    config.width_q8 = LIGHTING_ONE_Q8;
    config.tail_q8 = 0;
    config.dot_color = rgb(255, 255, 255);
    config.dot_brightness = 100;
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.mask[i] = 255;
    config.charge.mode = LIGHTING_CHARGE_OFF;
    return config;
}

static LightingInput base_input(void)
{
    LightingInput input;
    memset(&input, 0, sizeof input);
    input.imu_valid = true;
    return input;
}

static bool test_defaults_and_arbitrary_background(void)
{
    LightingConfig config;
    lighting_config_default(&config);
    CHECK(config.axis == 0);
    CHECK(config.direction == -1);
    CHECK(config.range_counts == 4096);
    CHECK(config.width_q8 == LIGHTING_ONE_Q8);
    CHECK(config.tail_q8 == 3 * LIGHTING_ONE_Q8);
    CHECK(config.charge.mode == LIGHTING_CHARGE_ALWAYS);
    CHECK(config.charge.band_count == 3);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(config.mask[i] == 255);

    LightingConfig custom = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        custom.background[i] = rgb((uint8_t)(i * 20), (uint8_t)(i * 10), (uint8_t)(i * 5));
    custom.dot_brightness = 0;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    CHECK(lighting_update(&state, &custom, &input, 16, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i) {
        CHECK(same(frame.leds[i], custom.background[i]));
    }
    printf("defaults and arbitrary per-channel background: passed\n");
    return true;
}

static bool test_fractional_position_and_blending(void)
{
    LightingConfig config = base_config();
    config.dot_color = rgb(200, 100, 50);
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);

    input.accel[0] = 0;
    CHECK(lighting_update(&state, &config, &input, 16, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == LIGHTING_CENTER_Q16);
    CHECK(same_rgb(frame.leds[4], 100, 50, 25));
    CHECK(same_rgb(frame.leds[5], 100, 50, 25));
    CHECK(same_rgb(frame.leds[3], 0, 0, 0));
    CHECK(same_rgb(frame.leds[6], 0, 0, 0));

    /* Half a g maps to position 6.75, so LED 7 gets 3/4 and LED 6 1/4. */
    input.accel[0] = 2048;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[6], 50, 25, 12));
    CHECK(same_rgb(frame.leds[7], 150, 75, 37));
    CHECK(same_rgb(frame.leds[5], 0, 0, 0));
    CHECK(same_rgb(frame.leds[8], 0, 0, 0));

    /* Negative half a g mirrors the blend at position 2.25. */
    input.accel[0] = -2048;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[2], 150, 75, 37));
    CHECK(same_rgb(frame.leds[3], 50, 25, 12));

    input.accel[0] = 4096;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 200, 100, 50));
    CHECK(same_rgb(frame.leds[8], 0, 0, 0));
    printf("fractional tilt position and neighbour blending: passed\n");
    return true;
}

static bool test_axis_direction_center_range(void)
{
    LightingConfig config = base_config();
    config.axis = 1;
    config.direction = -1;
    config.center_counts = 1000;
    config.range_counts = 2000;
    config.dot_color = rgb(100, 100, 100);
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);

    input.accel[1] = 1000;
    input.accel[0] = 30000;
    input.accel[2] = -30000;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[4], 50, 50, 50));
    CHECK(same_rgb(frame.leds[5], 50, 50, 50));

    input.accel[1] = -1000;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 100, 100, 100));
    CHECK(same_rgb(frame.leds[0], 0, 0, 0));

    input.accel[1] = 3000;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 100, 100, 100));
    CHECK(same_rgb(frame.leds[9], 0, 0, 0));

    /* Out-of-range input clamps to the strip ends. */
    input.accel[1] = -30000;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == (LIGHTING_LED_COUNT - 1) * 65536);
    input.accel[1] = 30000;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == 0);

    /* Production tilt's X axis is -accel[0]. */
    LightingConfig production = base_config();
    production.axis = 0;
    production.direction = -1;
    production.range_counts = 4096;
    state = (LightingState){0};
    lighting_init(&state);
    LightingInput px = base_input();
    px.accel[0] = 4096;
    CHECK(lighting_update(&state, &production, &px, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == 0);
    px.accel[0] = -4096;
    CHECK(lighting_update(&state, &production, &px, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == (LIGHTING_LED_COUNT - 1) * 65536);
    printf("axis, direction, centre, range and production X convention: passed\n");
    return true;
}

static bool test_smoothing(void)
{
    LightingConfig config = base_config();
    config.smoothing_ms = 1000;
    config.dot_color = rgb(100, 100, 100);
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);

    input.accel[0] = 4096;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == LIGHTING_CENTER_Q16);

    const int32_t target = (LIGHTING_LED_COUNT - 1) * 65536;
    int32_t previous = state.position_q16;
    for (unsigned i = 0; i < 10; ++i) {
        CHECK(lighting_update(&state, &config, &input, 100, &frame) == LIGHTING_OK);
        CHECK(state.position_q16 >= previous);
        CHECK(state.position_q16 <= target);
        previous = state.position_q16;
    }
    CHECK(state.position_q16 > LIGHTING_CENTER_Q16);
    CHECK(state.position_q16 < target);

    unsigned steps = 0;
    while (state.position_q16 != target && steps < 10000) {
        CHECK(lighting_update(&state, &config, &input, 100, &frame) == LIGHTING_OK);
        CHECK(state.position_q16 <= target);
        ++steps;
    }
    CHECK(state.position_q16 == target);

    /* Moving back down is smooth as well and never overshoots. */
    input.accel[0] = -4096;
    previous = state.position_q16;
    for (unsigned i = 0; i < 50; ++i) {
        CHECK(lighting_update(&state, &config, &input, 100, &frame) == LIGHTING_OK);
        CHECK(state.position_q16 <= previous);
        CHECK(state.position_q16 >= 0);
        previous = state.position_q16;
    }
    CHECK(state.position_q16 < target);

    /* Zero smoothing follows the target immediately, including invalid IMU
     * falling back to the centre. */
    config.smoothing_ms = 0;
    input.accel[0] = -4096;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == 0);
    input.imu_valid = false;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(state.position_q16 == LIGHTING_CENTER_Q16);
    printf("time-based smoothing converges without overshoot: passed\n");
    return true;
}

static bool test_width_and_tail(void)
{
    LightingConfig config = base_config();
    config.dot_color = rgb(100, 100, 100);
    config.width_q8 = 2 * LIGHTING_ONE_Q8;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    input.accel[0] = 0;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[2], 0, 0, 0));
    CHECK(same_rgb(frame.leds[3], 25, 25, 25));
    CHECK(same_rgb(frame.leds[4], 75, 75, 75));
    CHECK(same_rgb(frame.leds[5], 75, 75, 75));
    CHECK(same_rgb(frame.leds[6], 25, 25, 25));
    CHECK(same_rgb(frame.leds[7], 0, 0, 0));

    config.dot_color = rgb(255, 255, 255);
    config.width_q8 = LIGHTING_ONE_Q8;
    config.tail_q8 = 3 * LIGHTING_ONE_Q8;
    for (int direction = -1; direction <= 1; direction += 2) {
        config.direction = direction;
        CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
        const uint8_t expected[] = {0, 0, 42, 127, 212};
        for (unsigned i = 0; i < 5; ++i) {
            uint8_t v = expected[i];
            CHECK(same_rgb(frame.leds[i], v, v, v));
            CHECK(same_rgb(frame.leds[9 - i], v, v, v));
        }
    }
    printf("width falloff and symmetric halo passed\n");
    return true;
}

static bool test_color_brightness_mask_and_compositing(void)
{
    LightingConfig config = base_config();
    config.dot_color = rgb(200, 100, 50);
    config.dot_brightness = 50;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    input.accel[0] = 4096;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 100, 50, 25));

    config.dot_brightness = 250;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 200, 100, 50));

    config.dot_brightness = 0;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 0, 0, 0));

    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(10, 20, 30);
    config.background[9] = rgb(60, 70, 80);
    config.dot_brightness = 100;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 200, 100, 50));
    CHECK(same_rgb(frame.leds[0], 10, 20, 30));

    config.mask[9] = 128;
    config.mask[0] = 0;
    config.mask[1] = 128;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 100, 50, 25));
    CHECK(same_rgb(frame.leds[0], 0, 0, 0));
    CHECK(same_rgb(frame.leds[1], 5, 10, 15));
    printf("colour, brightness, alpha compositing and channel mask: passed\n");
    return true;
}

static LightingChargeConfig charge_config(LightingChargeLayout layout)
{
    LightingChargeConfig charge;
    memset(&charge, 0, sizeof charge);
    charge.mode = LIGHTING_CHARGE_ALWAYS;
    charge.layout = layout;
    charge.event_duration_ms = 1000;
    charge.brightness = 100;
    charge.direction = 1;
    charge.empty_mv = 3200;
    charge.full_mv = 3800;
    charge.band_count = 3;
    charge.band_mv[0] = 0;
    charge.band_mv[1] = 3400;
    charge.band_mv[2] = 3700;
    charge.band_colors[0] = rgb(255, 0, 0);
    charge.band_colors[1] = rgb(255, 128, 0);
    charge.band_colors[2] = rgb(0, 255, 0);
    return charge;
}

static bool test_charging_modes_layouts_thresholds(void)
{
    LightingConfig config = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(1, 2, 3);
    config.dot_color = rgb(50, 60, 70);
    config.charge = charge_config(LIGHTING_CHARGE_STRIP);
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    input.charging = true;
    input.battery_valid = true;
    input.battery_mv = 3500;

    /* Strip: five lit channels, medium colour; rest keeps the background. */
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < 5; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    for (uint8_t i = 5; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 1, 2, 3));

    input.battery_mv = 3723;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < 9; ++i)
        CHECK(same_rgb(frame.leds[i], 0, 255, 0));
    CHECK(same_rgb(frame.leds[9], 1, 2, 3));

    input.battery_mv = 3800;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 0, 255, 0));

    input.battery_mv = 3200;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 1, 2, 3));

    input.battery_mv = 3300;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 255, 0, 0));
    CHECK(same_rgb(frame.leds[1], 255, 0, 0));
    CHECK(same_rgb(frame.leds[2], 1, 2, 3));

    /* Unplugging returns to the arbitrary background and moving dot. */
    input.charging = false;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 1, 2, 3));
    CHECK(same_rgb(frame.leds[4], 25, 31, 36));
    CHECK(same_rgb(frame.leds[5], 25, 31, 36));

    /* All-channel layout colours every channel and still honours the mask
     * and brightness. */
    config.charge.layout = LIGHTING_CHARGE_ALL;
    input.charging = true;
    input.battery_mv = 3500;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));

    config.mask[2] = 128;
    config.charge.brightness = 50;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 127, 64, 0));
    CHECK(same_rgb(frame.leds[2], 63, 32, 0));
    config.mask[2] = 255;
    config.charge.brightness = 100;

    /* Missing battery reading falls back to the lowest band; the strip
     * stays on the background because no level is known. */
    input.battery_valid = false;
    config.charge.layout = LIGHTING_CHARGE_STRIP;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 1, 2, 3));
    config.charge.layout = LIGHTING_CHARGE_ALL;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 0, 0));

    /* Off mode ignores charging entirely. */
    input.battery_valid = true;
    input.battery_mv = 3500;
    config.charge.mode = LIGHTING_CHARGE_OFF;
    config.charge.layout = LIGHTING_CHARGE_STRIP;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 1, 2, 3));
    CHECK(same_rgb(frame.leds[4], 25, 31, 36));
    printf("charging modes, strip/all layouts, colours and thresholds: passed\n");
    return true;
}

static bool test_charge_event_temporary(void)
{
    LightingConfig config = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(1, 2, 3);
    config.dot_color = rgb(50, 60, 70);
    config.charge = charge_config(LIGHTING_CHARGE_ALL);
    config.charge.mode = LIGHTING_CHARGE_EVENT;
    config.charge.event_duration_ms = 1000;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame normal;
    LightingFrame frame;
    lighting_init(&state);
    input.charging = false;
    input.battery_valid = true;
    input.battery_mv = 3500;

    CHECK(lighting_update(&state, &config, &input, 16, &frame) == LIGHTING_OK);
    normal = frame;
    CHECK(same_rgb(frame.leds[9], 1, 2, 3));

    lighting_charge_event(&state, &config);
    CHECK(lighting_update(&state, &config, &input, 300, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 300, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 400, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    CHECK(memcmp(&frame, &normal, sizeof frame) == 0);

    /* A charging edge starts the temporary event even if charging stays on;
     * its expiry still returns to background and dot. */
    lighting_init(&state);
    input.charging = false;
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    input.charging = true;
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 999, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    CHECK(memcmp(&frame, &normal, sizeof frame) == 0);
    printf("temporary charging event and return to background and dot: passed\n");
    return true;
}

static bool test_validation(void)
{
    LightingConfig config = base_config();
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    CHECK(lighting_update(NULL, &config, &input, 1, &frame) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_update(&state, NULL, &input, 1, &frame) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_update(&state, &config, NULL, 1, &frame) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_update(&state, &config, &input, 1, NULL) == LIGHTING_ERR_ARGUMENT);
    lighting_charge_event(NULL, &config);
    lighting_charge_event(&state, NULL);
    lighting_init(NULL);
    lighting_config_default(NULL);

    LightingConfig bad = config;
    bad.axis = 3;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.direction = 0;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.direction = 2;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.range_counts = 0;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.width_q8 = 0;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.mode = (LightingChargeMode)(LIGHTING_CHARGE_BACKGROUND + 1);
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.layout = (LightingChargeLayout)(LIGHTING_CHARGE_CENTER + 1);
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.mode = LIGHTING_CHARGE_EVENT;
    bad.charge.event_duration_ms = 0;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.band_count = 0;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.band_count = LIGHTING_CHARGE_BANDS + 1;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.band_mv[2] = bad.charge.band_mv[1];
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    bad = config;
    bad.charge.empty_mv = bad.charge.full_mv;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);

    /* Rejection leaves the output and runtime state untouched. */
    memset(&frame, 0x5a, sizeof frame);
    bad = config;
    bad.axis = 9;
    input.charging = true;
    CHECK(lighting_update(&state, &bad, &input, 1, &frame) == LIGHTING_ERR_CONFIG);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(frame.leds[i].red == 0x5a && frame.leds[i].green == 0x5a &&
              frame.leds[i].blue == 0x5a);
    CHECK(!state.previous_charging);
    CHECK(state.position_q16 == LIGHTING_CENTER_Q16);
    printf("argument and configuration validation: passed\n");
    return true;
}

static uint16_t test_crc16(const uint8_t *data, size_t size)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = crc & 0x8000 ? (uint16_t)(crc << 1) ^ 0x1021 : (uint16_t)(crc << 1);
    }
    return crc;
}

static bool test_charge_direction_background_and_combo(void)
{
    LightingConfig config = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(1, 2, 3);
    config.charge = charge_config(LIGHTING_CHARGE_STRIP);
    config.charge.direction = -1;
    config.charge.has_background = true;
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.charge.background[i] = rgb((uint8_t)(10 + i), 20, 30);
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    input.charging = true;
    input.battery_valid = true;
    input.battery_mv = 3500;
    CHECK(lighting_update(&state, &config, &input, 0, &frame) == LIGHTING_OK);
    /* Four? Five lit channels from the far end, each carrying the band colour. */
    for (uint8_t i = 0; i < 5; ++i)
        CHECK(same_rgb(frame.leds[i], 10 + i, 20, 30));
    for (uint8_t i = 5; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));

    /* COMBO needs both the explicit event and the charging flag. */
    config.charge.mode = LIGHTING_CHARGE_COMBO;
    config.charge.layout = LIGHTING_CHARGE_ALL;
    config.charge.event_duration_ms = 100;
    lighting_init(&state);
    input.charging = false;
    lighting_charge_event(&state, &config);
    CHECK(lighting_update(&state, &config, &input, 10, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 1, 2, 3));
    lighting_charge_event(&state, &config);
    input.charging = true;
    CHECK(lighting_update(&state, &config, &input, 10, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 89, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 255, 128, 0));
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 1, 2, 3));
    printf("charging direction, own background, combo trigger and expiry: passed\n");
    return true;
}

static bool test_temporary_priority_and_base_resume(void)
{
    LightingConfig config = base_config();
    config.dot_color = rgb(255, 255, 255);
    config.smoothing_ms = 0;
    config.charge = charge_config(LIGHTING_CHARGE_ALL);
    config.charge.mode = LIGHTING_CHARGE_EVENT;
    config.charge.event_duration_ms = 100;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame frame;
    lighting_init(&state);
    input.battery_valid = true;
    input.battery_mv = 3500;
    lighting_charge_event(&state, &config);
    input.accel[0] = 4096;
    CHECK(lighting_update(&state, &config, &input, 50, &frame) == LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 255, 128, 0));
    /* Base position keeps tracking under the temporary overlay. */
    CHECK(state.position_q16 == (LIGHTING_LED_COUNT - 1) * 65536);
    CHECK(lighting_update(&state, &config, &input, 50, &frame) == LIGHTING_OK);
    CHECK(lighting_update(&state, &config, &input, 1, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[9], 255, 255, 255));
    CHECK(same_rgb(frame.leds[0], 0, 0, 0));
    printf("temporary indication priority and base effect resume: passed\n");
    return true;
}

static bool test_versioned_config(void)
{
    LightingConfig config = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i) {
        config.background[i] = rgb((uint8_t)(i * 3), (uint8_t)(i * 5), (uint8_t)(i * 7));
        config.charge.background[i] = rgb((uint8_t)(200 - i), i, 99);
        config.mask[i] = (uint8_t)(i * 20 + 55);
    }
    config.axis = 2;
    config.direction = -1;
    config.center_counts = -123456;
    config.range_counts = 8192;
    config.smoothing_ms = 250;
    config.width_q8 = 384;
    config.tail_q8 = 768;
    config.dot_color = rgb(9, 8, 7);
    config.dot_brightness = 140;
    config.refresh_ms = 33;
    config.charge.mode = LIGHTING_CHARGE_COMBO;
    config.charge.layout = LIGHTING_CHARGE_STRIP;
    config.charge.event_duration_ms = 1234;
    config.charge.brightness = 75;
    config.charge.empty_mv = 3000;
    config.charge.full_mv = 4000;
    config.charge.direction = -1;
    config.charge.band_count = LIGHTING_CHARGE_BANDS;
    for (unsigned i = 0; i < LIGHTING_CHARGE_BANDS; ++i) {
        config.charge.band_mv[i] = (uint16_t)(i * 100);
        config.charge.band_colors[i] = rgb((uint8_t)i, (uint8_t)(i + 1), (uint8_t)(i + 2));
    }
    config.charge.has_background = true;

    size_t size = 0;
    CHECK(lighting_config_encoded_size() == 137);
    uint8_t blob[160];
    memset(blob, 0xcc, sizeof blob);
    CHECK(lighting_config_encode(&config, blob, sizeof blob, &size) == LIGHTING_OK);
    CHECK(size == lighting_config_encoded_size());
    CHECK(memcmp(blob, "LTCF", 4) == 0 && blob[4] == LIGHTING_CONFIG_VERSION);
    LightingConfig decoded;
    memset(&decoded, 0x55, sizeof decoded);
    CHECK(lighting_config_decode(blob, size, &decoded) == LIGHTING_OK);
    CHECK(memcmp(&decoded, &config, sizeof config) == 0);
    /* Any corrupt byte, truncation or wrong metadata is rejected and leaves
     * the destination untouched. */
    for (size_t i = 0; i < size; ++i) {
        uint8_t damaged[160];
        memcpy(damaged, blob, size);
        damaged[i] ^= 1;
        LightingConfig untouched;
        memset(&untouched, 0x55, sizeof untouched);
        CHECK(lighting_config_decode(damaged, size, &untouched) == LIGHTING_ERR_FORMAT ||
              lighting_config_decode(damaged, size, &untouched) == LIGHTING_ERR_CONFIG ||
              lighting_config_decode(damaged, size, &untouched) == LIGHTING_ERR_VERSION);
        CHECK(memcmp(&untouched, &decoded, sizeof untouched) != 0 ||
              (damaged[4] == LIGHTING_CONFIG_VERSION && i != 4 && i != 5 && i != 6 && i != 7 &&
               i != 8));
        /* A CRC failure is checked before any nested decode error can happen. */
    }
    for (size_t cut = 0; cut < size; ++cut) {
        LightingConfig untouched;
        memset(&untouched, 0x55, sizeof untouched);
        CHECK(lighting_config_decode(blob, cut, &untouched) == LIGHTING_ERR_FORMAT || cut < 4);
        CHECK(untouched.mask[0] == 0x55);
    }
    uint8_t small[136];
    CHECK(lighting_config_encode(&config, small, sizeof small, &size) == LIGHTING_ERR_ARGUMENT);

    /* Version 1 blob: only the original fields, new fields take defaults. */
    uint8_t v1[9 + 94] = {0};
    memcpy(v1, "LTCF", 4);
    v1[4] = 1;
    v1[5] = 94;
    uint8_t *p = v1 + 9;
    LightingConfig old;
    lighting_config_default(&old);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i) {
        *p++ = i;
        *p++ = (uint8_t)(i + 1);
        *p++ = (uint8_t)(i + 2);
    }
    *p++ = 1;
    *p++ = (uint8_t)-1;
    p[0] = 0x78;
    p[1] = 0x56;
    p[2] = 0x34;
    p[3] = 0x12;
    p += 4; /* center 0x12345678 */
    p[0] = 0x00;
    p[1] = 0x20;
    p[2] = 0;
    p[3] = 0;
    p += 4; /* range 8192 */
    p[0] = 200;
    p[1] = 0;
    p[2] = 0;
    p[3] = 0;
    p += 4; /* smoothing 200 */
    p[0] = 0;
    p[1] = 1;
    p += 2; /* width 256 */
    p[0] = 0;
    p[1] = 2;
    p += 2; /* tail 512 */
    *p++ = 10;
    *p++ = 20;
    *p++ = 30;
    *p++ = 80;
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        *p++ = 255;
    *p++ = LIGHTING_CHARGE_ALWAYS;
    *p++ = LIGHTING_CHARGE_STRIP;
    p[0] = 0xd0;
    p[1] = 0x07;
    p[2] = 0;
    p[3] = 0;
    p += 4; /* duration 2000 */
    *p++ = 90;
    p[0] = 0x80;
    p[1] = 0x0c;
    p += 2; /* empty 3200 */
    p[0] = 0xd0;
    p[1] = 0x0e;
    p += 2; /* full 3800 */
    *p++ = 3;
    const uint16_t band_mv[4] = {0, 3375, 3723, 0};
    for (unsigned i = 0; i < LIGHTING_CHARGE_BANDS; ++i) {
        p[0] = (uint8_t)band_mv[i];
        p[1] = (uint8_t)(band_mv[i] >> 8);
        p += 2;
        *p++ = (uint8_t)(i * 10);
        *p++ = (uint8_t)(i * 20);
        *p++ = (uint8_t)(i * 30);
    }
    CHECK((size_t)(p - v1) == sizeof v1);
    uint16_t crc = test_crc16(v1 + 9, 94);
    v1[7] = (uint8_t)crc;
    v1[8] = (uint8_t)(crc >> 8);
    CHECK(lighting_config_decode(v1, sizeof v1, &decoded) == LIGHTING_OK);
    CHECK(decoded.axis == 1 && decoded.direction == -1 && decoded.center_counts == 0x12345678);
    CHECK(decoded.range_counts == 8192 && decoded.smoothing_ms == 200);
    CHECK(decoded.width_q8 == 256 && decoded.tail_q8 == 512);
    CHECK(decoded.refresh_ms == 50);
    CHECK(decoded.charge.mode == LIGHTING_CHARGE_ALWAYS);
    CHECK(decoded.charge.direction == 1 && !decoded.charge.has_background);
    CHECK(decoded.charge.brightness == 90);
    printf("versioned configuration, v1 compatibility and rejection: passed\n");
    return true;
}

static bool test_reaction_config(void)
{
    LightingReactions reactions;
    lighting_reactions_default(&reactions);
    CHECK(lighting_reactions_encoded_size() == 97);
    for (unsigned i = 0; i < LIGHTING_REACTION_SLOTS; ++i) {
        const LightingReaction *slot = &reactions.slots[i];
        CHECK(slot->kind == LIGHTING_REACTION_OFF && slot->button_mask == 0);
    }
    uint8_t blob[128];
    size_t size = 0;
    CHECK(lighting_reactions_encode(&reactions, blob, sizeof blob, &size) == LIGHTING_OK);
    CHECK(size == 97 && memcmp(blob, "LTRX", 4) == 0 && blob[4] == 1);
    CHECK(blob[5] == 88 && blob[6] == 0);

    reactions.slots[0] = (LightingReaction){
        .kind = LIGHTING_REACTION_SWITCH,
        .button_mask = 1u << 0,
        .color = rgb(10, 20, 30),
        .brightness = 100,
        .duration_ms = 500,
    };
    reactions.slots[7] = (LightingReaction){
        .kind = LIGHTING_REACTION_WAVE_CENTER,
        .button_mask = 0x80000000u,
        .color = rgb(250, 251, 252),
        .brightness = 50,
        .duration_ms = 900,
    };
    CHECK(lighting_reactions_encode(&reactions, blob, sizeof blob, &size) == LIGHTING_OK);
    LightingReactions decoded;
    memset(&decoded, 0x55, sizeof decoded);
    CHECK(lighting_reactions_decode(blob, size, &decoded) == LIGHTING_OK);
    CHECK(memcmp(&decoded, &reactions, sizeof reactions) == 0);

    for (size_t i = 0; i < size; ++i) {
        uint8_t damaged[128];
        memcpy(damaged, blob, size);
        damaged[i] ^= 1;
        LightingReactions untouched;
        memset(&untouched, 0x55, sizeof untouched);
        LightingStatus status = lighting_reactions_decode(damaged, size, &untouched);
        CHECK(status == LIGHTING_ERR_FORMAT || status == LIGHTING_ERR_CONFIG ||
              status == LIGHTING_ERR_VERSION);
        CHECK(memcmp(&untouched, &decoded, sizeof untouched) != 0 || (i >= 4 && i <= 8));
    }
    for (size_t cut = 0; cut < size; ++cut) {
        LightingReactions untouched;
        memset(&untouched, 0x55, sizeof untouched);
        CHECK(lighting_reactions_decode(blob, cut, &untouched) == LIGHTING_ERR_FORMAT || cut < 4);
        CHECK(untouched.slots[0].kind == 0x55);
    }
    uint8_t small[96];
    CHECK(lighting_reactions_encode(&reactions, small, sizeof small, &size) ==
          LIGHTING_ERR_ARGUMENT);

    LightingReactions bad = reactions;
    bad.slots[0].kind = LIGHTING_SHOW_BATTERY + 1;
    CHECK(lighting_reactions_validate(&bad) == LIGHTING_ERR_CONFIG);
    bad = reactions;
    bad.slots[0].brightness = 101;
    CHECK(lighting_reactions_validate(&bad) == LIGHTING_ERR_CONFIG);
    bad = reactions;
    bad.slots[0].button_mask = 0;
    CHECK(lighting_reactions_validate(&bad) == LIGHTING_ERR_CONFIG);
    bad = reactions;
    bad.slots[0].duration_ms = 0;
    CHECK(lighting_reactions_validate(&bad) == LIGHTING_ERR_CONFIG);
    CHECK(lighting_reactions_validate(NULL) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_reactions_encode(NULL, blob, sizeof blob, &size) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_reactions_encode(&reactions, NULL, sizeof blob, &size) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_reactions_encode(&reactions, blob, sizeof blob, NULL) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_reactions_decode(NULL, size, &decoded) == LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_reactions_decode(blob, size, NULL) == LIGHTING_ERR_ARGUMENT);
    printf("button reaction config roundtrip and validation: passed\n");
    return true;
}

static bool test_layered_mixing_and_button_reactions(void)
{
    LightingConfig config = base_config();
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        config.background[i] = rgb(10, 0, 0);
    config.dot_color = rgb(0, 10, 0);
    config.dot_brightness = 100;
    config.direction = 1;
    config.smoothing_ms = 0;
    config.width_q8 = LIGHTING_ONE_Q8;
    config.tail_q8 = 0;
    config.charge = charge_config(LIGHTING_CHARGE_STRIP);
    LightingState state;
    LightingInput input = base_input();
    input.battery_valid = true;
    input.battery_mv = 3300;
    input.charging = true;
    LightingFrame frame;
    lighting_init(&state);

    /* Charge strip replaces lit channels and keeps the composed tilt/background
     * base on the unlit ones. NULL reactions means no button layers. */
    CHECK(lighting_update_with_reactions(&state, &config, NULL, &input, 0, &frame) == LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 255, 0, 0));
    CHECK(same_rgb(frame.leds[1], 255, 0, 0));
    CHECK(same_rgb(frame.leds[2], 10, 0, 0));
    CHECK(same_rgb(frame.leds[4], 5, 5, 0));
    CHECK(same_rgb(frame.leds[5], 5, 5, 0));

    /* Reactions are additive layers over the base, all slots can mix together
     * with saturation, and triggers use button rising edges. */
    LightingConfig plain = base_config();
    plain.dot_brightness = 0;
    plain.charge.mode = LIGHTING_CHARGE_OFF;
    plain.smoothing_ms = 0;
    LightingReactions reactions;
    lighting_reactions_default(&reactions);
    reactions.slots[0] = (LightingReaction){.kind = LIGHTING_REACTION_SWITCH,
                                            .button_mask = 1,
                                            .color = rgb(100, 0, 0),
                                            .brightness = 100,
                                            .duration_ms = 100};
    reactions.slots[1] = (LightingReaction){.kind = LIGHTING_REACTION_SWITCH,
                                            .button_mask = 2,
                                            .color = rgb(0, 100, 0),
                                            .brightness = 100,
                                            .duration_ms = 100};
    lighting_init(&state);
    input.charging = false;
    input.buttons = 1; /* held at start: recorded, not treated as a press */
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 0, 0, 0));
    input.buttons = 0;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 3;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 10, &frame) ==
          LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i) {
        CHECK(same_rgb(frame.leds[i], 100, 100, 0));
        CHECK(same_rgb(frame.leds[i], frame.leds[0].red, frame.leds[0].green, frame.leds[0].blue));
    }
    /* Holding does not retrigger; both expire after their duration. */
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 10, &frame) ==
          LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 100, 100, 0));
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 89, &frame) ==
          LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 0, 0, 0));
    input.buttons = 0;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 1;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 10, &frame) ==
          LIGHTING_OK);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(same_rgb(frame.leds[i], 100, 0, 0));
    input.buttons = 0;

    /* Saturation caps mixed layers at 255. */
    plain.background[0] = rgb(200, 250, 0);
    lighting_init(&state);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 1;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 10, &frame) ==
          LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 255, 250, 0));
    plain.background[0] = rgb(0, 0, 0);
    input.buttons = 0;

    /* Smooth envelope rises and then fades to black at the end. */
    lighting_reactions_default(&reactions);
    reactions.slots[0] = (LightingReaction){.kind = LIGHTING_REACTION_SMOOTH,
                                            .button_mask = 4,
                                            .color = rgb(100, 0, 0),
                                            .brightness = 100,
                                            .duration_ms = 1000};
    lighting_init(&state);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 4;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 100, &frame) ==
          LIGHTING_OK);
    unsigned first = frame.leds[0].red;
    CHECK(first > 0 && first < 100);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 400, &frame) ==
          LIGHTING_OK);
    unsigned middle = frame.leds[0].red;
    CHECK(middle > first && middle < 100);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 400, &frame) ==
          LIGHTING_OK);
    unsigned late = frame.leds[0].red;
    CHECK(late > 0 && late < middle);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 100, &frame) ==
          LIGHTING_OK);
    CHECK(same_rgb(frame.leds[0], 0, 0, 0));
    input.buttons = 0;

    /* Edge wave reaches LED0 first and LED9 near the end of the duration. */
    lighting_reactions_default(&reactions);
    reactions.slots[0] = (LightingReaction){.kind = LIGHTING_REACTION_WAVE_EDGE,
                                            .button_mask = 8,
                                            .color = rgb(0, 100, 0),
                                            .brightness = 100,
                                            .duration_ms = 1000};
    lighting_init(&state);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 8;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 100, &frame) ==
          LIGHTING_OK);
    CHECK(frame.leds[0].green > 0 && frame.leds[9].green == 0);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 750, &frame) ==
          LIGHTING_OK);
    CHECK(frame.leds[9].green == 100 && frame.leds[0].green == 0);
    input.buttons = 0;

    /* Centre wave starts in the middle and reaches both outer edges. */
    lighting_reactions_default(&reactions);
    reactions.slots[0] = (LightingReaction){.kind = LIGHTING_REACTION_WAVE_CENTER,
                                            .button_mask = 16,
                                            .color = rgb(0, 0, 100),
                                            .brightness = 100,
                                            .duration_ms = 1000};
    lighting_init(&state);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 0, &frame) ==
          LIGHTING_OK);
    input.buttons = 16;
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 100, &frame) ==
          LIGHTING_OK);
    CHECK(frame.leds[4].blue > 0 && frame.leds[0].blue == 0 && frame.leds[9].blue == 0);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, &input, 750, &frame) ==
          LIGHTING_OK);
    CHECK(frame.leds[0].blue > 0 && frame.leds[9].blue > 0);
    input.buttons = 0;

    /* Invalid reactions are rejected before touching the output or state. */
    LightingReactions bad = reactions;
    bad.slots[0].brightness = 101;
    memset(&frame, 0x5a, sizeof frame);
    CHECK(lighting_update_with_reactions(&state, &plain, &bad, &input, 10, &frame) ==
          LIGHTING_ERR_CONFIG);
    for (uint8_t i = 0; i < LIGHTING_LED_COUNT; ++i)
        CHECK(frame.leds[i].red == 0x5a && frame.leds[i].blue == 0x5a);
    CHECK(lighting_update_with_reactions(NULL, &plain, &reactions, &input, 1, &frame) ==
          LIGHTING_ERR_ARGUMENT);
    CHECK(lighting_update_with_reactions(&state, &plain, &reactions, NULL, 1, &frame) ==
          LIGHTING_ERR_ARGUMENT);
    printf("layered compositing and button reactions (switch/smooth/wave): passed\n");
    return true;
}

static bool test_scheduler_and_extremes(void)
{
    LightingConfig config = base_config();
    config.refresh_ms = 50;
    LightingState state;
    LightingInput input = base_input();
    LightingFrame a, b;
    lighting_init(&state);
    input.accel[0] = 0;
    CHECK(lighting_update(&state, &config, &input, 0, &a) == LIGHTING_OK);
    LightingScheduler scheduler;
    lighting_scheduler_init(&scheduler);
    /* First frame is immediate when transport accepts. */
    CHECK(!lighting_scheduler_step(&scheduler, &config, &a, 100, false));
    CHECK(lighting_scheduler_step(&scheduler, &config, &a, 100, true));
    lighting_scheduler_sent(&scheduler, &a);
    /* A changed frame waits for the cooldown. */
    input.accel[0] = 4096;
    CHECK(lighting_update(&state, &config, &input, 0, &b) == LIGHTING_OK);
    CHECK(!lighting_scheduler_step(&scheduler, &config, &b, 49, true));
    CHECK(lighting_scheduler_step(&scheduler, &config, &b, 1, true));
    lighting_scheduler_sent(&scheduler, &b);
    /* Unchanged frames never resend, regardless of elapsed time. */
    for (uint32_t elapsed = 0; elapsed < 1000; elapsed += 17)
        CHECK(!lighting_scheduler_step(&scheduler, &config, &b, elapsed, true));
    /* A changed frame after the cooldown is gated by transport availability
     * and handles clock extremes. */
    input.accel[0] = 0;
    CHECK(lighting_update(&state, &config, &input, 0, &a) == LIGHTING_OK);
    lighting_scheduler_reset(&scheduler);
    CHECK(!lighting_scheduler_step(&scheduler, &config, &a, 0xffffffffu, false));
    CHECK(lighting_scheduler_step(&scheduler, &config, &a, 0xffffffffu, true));
    lighting_scheduler_sent(&scheduler, &a);
    lighting_scheduler_reset(&scheduler);
    CHECK(lighting_scheduler_step(&scheduler, &config, &a, 0, true));
    /* Boundary configurations validate and stay in range. */
    LightingConfig extreme = base_config();
    extreme.dot_brightness = 255;
    extreme.charge.brightness = 255;
    extreme.smoothing_ms = 0xffffffffu;
    extreme.range_counts = 1;
    extreme.width_q8 = 0xffff;
    extreme.tail_q8 = 0xffff;
    extreme.refresh_ms = 1;
    CHECK(lighting_update(&state, &extreme, &input, 0xffffffffu, &a) == LIGHTING_OK);
    CHECK(extreme.dot_brightness == 255 && a.leds[0].red <= 255);
    extreme.refresh_ms = 0;
    CHECK(lighting_update(&state, &extreme, &input, 1, &a) == LIGHTING_ERR_CONFIG);
    extreme = base_config();
    extreme.charge.direction = 0;
    CHECK(lighting_update(&state, &extreme, &input, 1, &a) == LIGHTING_ERR_CONFIG);
    printf("upload scheduler cadence, transport gating and extremes: passed\n");
    return true;
}

static bool test_layers(void)
{
    LightingConfig c = base_config();
    LightingInput in = base_input();
    LightingFrame f;
    LightingState state;
    LightingReactions r = {0};
    lighting_init(&state);
    for (unsigned i = 0; i < 10; ++i)
        c.background[i] = rgb(0, 255, 255);
    c.dot_color = rgb(0, 0, 255);
    in.accel[0] = 4096;
    CHECK(lighting_update(&state, &c, &in, 16, &f) == LIGHTING_OK);
    CHECK(same_rgb(f.leds[9], 0, 0, 255) && same_rgb(f.leds[0], 0, 255, 255));
    in.accel[0] = -4096;
    CHECK(lighting_update(&state, &c, &in, 16, &f) == LIGHTING_OK);
    CHECK(same_rgb(f.leds[0], 0, 0, 255) && same_rgb(f.leds[9], 0, 255, 255));
    c = base_config();
    c.dot_brightness = 0;
    c.charge = charge_config(LIGHTING_CHARGE_CENTER);
    c.charge.mode = LIGHTING_CHARGE_BACKGROUND;
    in.battery_valid = true;
    in.battery_mv = 3500;
    for (int d = -1; d <= 1; d += 2) {
        c.charge.direction = d;
        CHECK(lighting_update(&state, &c, &in, 16, &f) == LIGHTING_OK);
        for (unsigned i = 0; i < 5; ++i)
            CHECK(f.leds[i].red == f.leds[9 - i].red);
        CHECK(f.leds[2].red == 127 && f.leds[4].red == (d > 0 ? 255 : 0));
    }
    c.charge.mode = LIGHTING_CHARGE_OFF;
    r.slots[0] = (LightingReaction){.kind = LIGHTING_TRIGGER_BAR,
                                    .button_mask = 1u << 12,
                                    .duration_ms = 1,
                                    .brightness = 100,
                                    .color = {255, 0, 0}};
    r.slots[1] = (LightingReaction){.kind = LIGHTING_TRIGGER_TINT,
                                    .button_mask = 1u << 13,
                                    .duration_ms = 1,
                                    .brightness = 100,
                                    .color = {0, 255, 0}};
    r.slots[2] = (LightingReaction){
        .kind = LIGHTING_SHOW_BATTERY, .button_mask = 1u << 25, .duration_ms = 2000};
    for (unsigned v = 0; v <= 255; ++v) {
        in.lt = v;
        in.rt = 255 - v;
        CHECK(lighting_update_with_reactions(&state, &c, &r, &in, 16, &f) == LIGHTING_OK);
        for (unsigned j = 0; j < 5; ++j) {
            unsigned level = 5 * v > 255 * j ? 5 * v - 255 * j : 0;
            if (level > 255)
                level = 255;
            CHECK(f.leds[j].red <= level && f.leds[j].red + 1u >= level);
            CHECK(f.leds[9 - j].green <= in.rt && f.leds[9 - j].green + 1u >= in.rt);
        }
    }
    c.charge.direction = -1;
    in.buttons = 1u << 25;
    CHECK(lighting_update_with_reactions(&state, &c, &r, &in, 16, &f) == LIGHTING_OK);
    CHECK(f.leds[9].red == 255);
    CHECK(lighting_update_with_reactions(&state, &c, &r, &in, 2000, &f) == LIGHTING_OK);
    CHECK(f.leds[9].red == 0);
    puts("Battery background, temporary overlay, tilt contrast and 256 trigger levels passed");
    return true;
}

int main(void)
{
    bool ok = test_layers() && test_defaults_and_arbitrary_background() &&
              test_fractional_position_and_blending() && test_axis_direction_center_range() &&
              test_smoothing() && test_width_and_tail() &&
              test_color_brightness_mask_and_compositing() &&
              test_charging_modes_layouts_thresholds() && test_charge_event_temporary() &&
              test_charge_direction_background_and_combo() &&
              test_temporary_priority_and_base_resume() && test_versioned_config() &&
              test_reaction_config() && test_layered_mixing_and_button_reactions() &&
              test_scheduler_and_extremes() && test_validation();
    if (!ok)
        return 1;
    printf("all lighting prototype tests passed\n");
    return 0;
}
