#include "engine.h"
#include "channels.h"
#include "stream.h"
#include "driver/motors.h"
#include "system/device.h"
#include <stdbool.h>
#include <string.h>

extern const uint32_t trigger_timing[2];

HapticEngine engine;
HapticProfile overrides;
uint8_t custom_trigger[2], custom_grip[2];
uint8_t grip_stream;

static void load_profile(const HapticProfile *profile)
{
    load_trigger(0, profile);
    load_trigger(1, profile);
    load_grip(0, profile);
    load_grip(1, profile);
}

void haptics_init(void)
{
    device_info();
    grip_stream = 0;
    bands_init();
    tone_init(trigger_timing);
    tone_status();
    effects_init();
    rumble_init();
    ranges_init();
    memset(&overrides, 0, sizeof overrides);
    overrides.version = 2;
    memset(custom_trigger, 0, sizeof custom_trigger);
    memset(custom_grip, 0, sizeof custom_grip);
    for (uint8_t i = 0; i < 2; ++i) {
        engine.trigger[i].mode = 2;
        engine.trigger[i].start = 0;
        engine.trigger[i].gain = 64;
        engine.trigger[i].threshold = 1;
        engine.grip[i].mode = 1;
        engine.grip[i].gain = 64;
        configure_trigger_wave(i, 2, 64, 1);
        configure_grip_wave(i, 1, 64);
    }
    load_profile(haptic_profile());
}

const HapticProfile *haptic_overrides(void)
{
    overrides.version = 2;
    return &overrides;
}

uint8_t trigger_mode(uint8_t side)
{
    if (side > 1)
        return 0;
    return engine.trigger[side].mode;
}

uint8_t grip_mode(uint8_t side)
{
    if (side > 1)
        return 0;
    return engine.grip[side].mode;
}

uint8_t trigger_threshold(uint8_t side)
{
    if (side > 1)
        return 1;
    return engine.trigger[side].threshold;
}

void test_grips(uint8_t left, uint8_t right)
{
    if (!grip_stream)
        drive_grips(left, right);
}

uint8_t has_grip_stream(void)
{
    return grip_stream;
}

void reset_stream_inputs(void)
{
    set_stream_thresholds(0, 0);
    set_stream_inputs(0, 0);
}

void test_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right)
{
    set_stream_gains(lt, rt, left, right);
}

void stop_test_motors(void)
{
    stop_motors();
}

void cancel_pulse(void)
{
    engine.left = 0;
    engine.right = 0;
    engine.remaining = 0;
    engine.long_delay = 0;
    engine.short_delay = 0;
    engine.playing = false;
    engine.locked = 0;
    engine.lock_ms = 0;
    engine.silence_ms = 0;
    silence_grips();
}

void start_pulse(uint16_t on, uint16_t off, uint8_t left, uint8_t right, uint8_t repeat)
{
    engine.on = on;
    engine.off = off;
    engine.pulse_left = left;
    engine.pulse_right = right;
    engine.repeat = repeat;
    engine.count = 0;
    engine.playing = true;
    engine.high = true;
    engine.phase_ms = on;
    engine.left = left;
    engine.right = right;
    engine.remaining = on;
    set_grip_levels(left, right);
}

void start_long_pulse(void)
{
    engine.locked = 1;
    engine.playing = false;
    engine.left = 190;
    engine.right = 200;
    engine.remaining = 400;
    engine.long_delay = 50;
    engine.short_delay = 0;
    set_grip_levels(190, 200);
}

void start_short_pulse(void)
{
    engine.remaining = 200;
    engine.playing = false;
    engine.locked = 1;
    engine.short_delay = 50;
    engine.left = 165;
    engine.right = 171;
    engine.long_delay = 0;
    set_grip_levels(165, 171);
}

uint8_t pulse_locked(void)
{
    return engine.locked != 0;
}
