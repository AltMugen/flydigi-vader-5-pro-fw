/* What input/ makes of one scan before the axes are calibrated: the buttons,
 * the host's overrides, the battery gauge, the rounding of the gyro bias and
 * the activity. The board's readings are stood in for here. */
#include "base/sampling.h"
#include "input/activity.h"
#include "input/battery.h"
#include "input/gyro.h"
#include "input/overrides.h"
#include "input/sample.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const RawAxes measured = {1024, 2000, 1234, 4095, 1, 90};
static ButtonPins pins = {{0, 0, 0, 1}};

void read_axes(RawAxes *axes)
{
    *axes = measured;
}

void read_buttons(ButtonPins *out)
{
    *out = pins;
}

SwitchPosition read_mode_switch(void)
{
    return SWITCH_AT_NS;
}

static struct {
    RawAxes axes;
    Switches switches;
    CompanionInput companion;
    Controls controls;
} pass;

static void scan(void)
{
    controls_sample(&pass.axes, &pass.switches, &pass.companion, &pass.controls);
    assert(pass.controls.buttons_valid);
}

static void check_companion(void)
{
    static const uint8_t held[4] = {0x11, 0x42, 0x80, 0}, none[4];
    controls_init();
    memcpy(pass.companion.buttons, held, 4);
    pass.companion.valid = 1;
    /* The last packet stands in for up to five that are missing. */
    for (unsigned missed = 0; missed < 7; ++missed) {
        if (missed) {
            memset(pass.companion.buttons, 0, 4);
            pass.companion.valid = 0;
        }
        scan();
        assert(!memcmp(pass.controls.buttons.bytes, missed <= 5 ? held : none, 4));
        assert(pass.switches.present && pass.switches.mode == SWITCH_AT_NS);
        assert(!memcmp(&pass.axes, &measured, sizeof measured));
    }

    /* Home is the main board's own button, down after eight scans. */
    pins.level[0] = 1;
    for (unsigned n = 1; n < 10; ++n) {
        scan();
        Buttons home = {.home = n >= 8};
        assert(pass.controls.buttons.mask == home.mask);
    }
    puts("Five missed scans and the Home button passed");
}

static void check_overrides(void)
{
    uint8_t values[22];
    for (unsigned i = 0; i < sizeof values; ++i)
        values[i] = i + 1;
    static const uint8_t none[4];
    for (unsigned flags = 0; flags < 32; ++flags) {
        memset(&pass, 0, sizeof pass);
        controls_init();
        override_controls(flags, values, sizeof values);
        scan();
        assert(!memcmp(pass.controls.buttons.bytes, flags & 1 ? values : none, 4));
        assert(!memcmp(pass.companion.buttons, flags & 1 ? values : none, 4));
        assert(!memcmp(&pass.axes, flags & 8 ? values + 6 : (const uint8_t *)&measured, 12));
        assert(pass.switches.present && pass.switches.mode == (flags & 2 ? values[4] : 3));
        CompanionInput expected = {0};
        if (flags & 16)
            expected = (CompanionInput){.valid = 1, .link = 20, .power = 21, .active = 22};
        memcpy(expected.buttons, pass.companion.buttons, 4);
        assert(!memcmp(&pass.companion, &expected, sizeof expected));
    }
    clear_overrides();
    puts("32 masks of overrides passed");
}

static void check_battery(void)
{
    for (unsigned charging = 0; charging < 2; ++charging) {
        const uint16_t *curve = charging ? charging_mv : discharging_mv;
        for (unsigned old = 0; old < 11; ++old) {
            for (unsigned i = 0; i < 11; ++i) {
                /* Moving up a step takes 5 mV more than staying below it. */
                unsigned limit = curve[i] + (i >= old ? 5 : 0);
                for (unsigned above = 0; above < 2; ++above) {
                    BatteryGauge gauge;
                    battery_gauge_init(&gauge);
                    gauge.step = old;
                    unsigned step = i + above > 10 ? 10 : i + above;
                    assert(battery_bars(&gauge, limit + above, charging) == (step + 1) / 2);
                    assert(gauge.step == step);
                }
            }
        }
    }
    puts("Every step of the battery curves and their hysteresis passed");
}

static void check_bias(void)
{
    static const struct {
        int32_t q8;
        int16_t whole;
    } cases[] = {{127, 0}, {128, 1}, {129, 1}, {-127, 0}, {-128, -1}, {-384, -2}};
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        GyroCalibration gyro;
        gyro_reset(&gyro);
        gyro.bias_q8[i % 3] = cases[i].q8;
        int16_t bias[3] = {-1, -1, -1};
        gyro_offsets(&gyro, bias);
        for (unsigned axis = 0; axis < 3; ++axis)
            assert(bias[axis] == (axis == i % 3 ? cases[i].whole : 0));
    }
    puts("Signed rounding of the gyro bias passed");
}

static void check_activity(void)
{
    static const struct {
        int16_t value;
        bool active;
    } cases[] = {{24576, false}, {-24576, false}, {24577, true}, {-24577, true}, {INT16_MIN, true}};
    activity_init();
    for (unsigned axis = 0; axis < 4; ++axis) {
        for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
            Controls controls = {.axes_valid = 1};
            controls.sticks[axis] = cases[i].value;
            assert(activity_detect(&controls) == cases[i].active);
            controls.axes_valid = 0;
            assert(!activity_detect(&controls));
        }
    }

    /* A changed button counts, and so does the first sample there is. */
    Controls controls = {.buttons_valid = 1};
    assert(activity_detect(&controls) && !activity_detect(&controls));
    controls.buttons.mask = 1u << 31;
    assert(activity_detect(&controls) && !activity_detect(&controls));
    controls.buttons_valid = 0;
    controls.buttons.mask = 0;
    assert(!activity_detect(&controls));
    puts("Activity of the sticks and the buttons passed");
}

int main(void)
{
    check_companion();
    check_overrides();
    check_battery();
    check_bias();
    check_activity();
    return 0;
}
