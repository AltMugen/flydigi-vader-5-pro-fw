/* The reports made from one pass of the controls: the radio chip's two input
 * frames, the display board's report and the legacy reports of the snapshots.
 * With them go the answers to the frames the radio chip sends on its own. The
 * settings, the link and the display's events are stood in for here. */
#include "base/buttons.h"
#include "base/clock.h"
#include "base/wire.h"
#include "display/board_output.h"
#include "mapping/pad_keys.h"
#include "protocol/companion.h"
#include "protocol/input_snapshot.h"
#include "protocol/reports.h"
#include "protocol/transport.h"
#include "system/change_queue.h"
#include "system/companion_power.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/settings.h"
#include "system/status.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Settings config;
static DeviceStatus status;
static bool raw_axes;
static unsigned display_events;
static const DisplayEvent display_event = {.type = DISPLAY_EVENT_SHUTDOWN};

const Settings *settings(void)
{
    return &config;
}

const DeviceStatus *device_status(void)
{
    return &status;
}

bool factory_raw_axes(void)
{
    return raw_axes;
}

uint32_t ticks(void)
{
    return 0;
}

bool display_event_pending(void)
{
    return display_events != 0;
}

bool take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    assert(display_events && capacity == sizeof display_event.data);
    --display_events;
    *type = display_event.type;
    *length = 0;
    (void)data;
    return true;
}

/* The link of the radio chip is test_reports.py's; no frame here has one. */
CompanionLink companion_mode(void)
{
    assert(!"not asked for here");
    return COMPANION_LINK_NONE;
}

void set_radio_version(const uint8_t version[2])
{
    (void)version;
    assert(!"not asked for here");
}

void request_pairing(Transport transport, LinkStatus link)
{
    (void)transport, (void)link;
    assert(!"not asked for here");
}

static uint8_t sent[REPORT_SIZE];

void send_priority(const uint8_t *frame)
{
    memcpy(sent, frame, sizeof sent);
}

static uint8_t sum(const uint8_t *frame)
{
    uint8_t total = 0;
    for (unsigned i = 2; i < REPORT_SIZE - 1; ++i)
        total += frame[i];
    return total;
}

typedef bool Builder(uint8_t *frame, const Inputs *inputs);

/* Builds a frame between two guards and compares it. The checksum is added
 * to what is expected, and the inputs must come out as they went in. */
static void expect_frame(Builder *build, const Inputs *inputs, uint8_t *expected)
{
    uint8_t buffer[REPORT_SIZE + 2];
    memset(buffer, '!', sizeof buffer);
    Inputs before;
    memcpy(&before, inputs, sizeof before);
    assert(build(buffer + 1, inputs));
    expected[REPORT_SIZE - 1] = sum(expected);
    assert(!memcmp(buffer + 1, expected, REPORT_SIZE));
    assert(buffer[0] == '!' && buffer[REPORT_SIZE + 1] == '!');
    assert(!memcmp(&before, inputs, sizeof before));
}

static Inputs sample(void)
{
    Inputs in;
    memset(&in, 0, sizeof in);
    in.raw.axes = (RawAxes){.lx = 0, .ly = 1, .rx = 2048, .ry = 4095};
    memcpy(in.raw.gyro, (int16_t[]){INT16_MIN, INT16_MAX, 27}, sizeof in.raw.gyro);
    memcpy(in.raw.accel, (int16_t[]){-23, -4, 0}, sizeof in.raw.accel);
    memcpy(in.controls.sticks, (int16_t[]){INT16_MIN, -1, 0, INT16_MAX}, sizeof in.controls.sticks);
    memcpy(in.controls.mapped.sticks, (int16_t[]){INT16_MAX, 0, -1, INT16_MIN},
           sizeof in.controls.mapped.sticks);
    in.controls.mapped.lt = 0x55;
    in.controls.mapped.rt = 0xaa;
    in.controls.mapped.valid = 1;
    return in;
}

static void check_dinput(void)
{
    Inputs in = sample();
    for (unsigned raw = 0; raw < 2; ++raw) {
        raw_axes = raw;
        for (unsigned level = 0; level < 256; ++level) {
            in.controls.lt_analog = level & 1;
            in.controls.rt_analog = level & 2;
            memcpy(in.controls.buttons.bytes, (uint8_t[]){level, 0x41, 0xc3, 0x18}, 4);
            in.controls.lt = level;
            in.controls.rt = 255 - level;

            uint8_t out[REPORT_SIZE] = {0x5a, 0xa5, 0xef};
            if (raw)
                memcpy(out + 3, &in.raw.axes, 8);
            else
                memcpy(out + 3, in.controls.sticks, 8);
            memcpy(out + 11, in.controls.buttons.bytes, 4);
            /* A trigger past 64 is a button too: the bits of LT and RT. */
            out[12] |= (level > 64) << 4 | (255 - level > 64) << 5;
            out[15] = level;
            out[16] = 255 - level;
            /* The gyroscope in the accelerometer's axes. The first axis is
             * negated, and at its lowest it stays in range. */
            memcpy(out + 17, (int16_t[]){INT16_MAX, 27, INT16_MAX}, 6);
            memcpy(out + 23, in.raw.accel, 6);
            out[30] = raw | !(level & 2) << 1 | !(level & 1) << 2;
            expect_frame(build_dinput, &in, out);
        }
    }
    raw_axes = false;
    puts("512 DInput frames passed");
}

/* The bit of an XInput report for each mapped key; the last two keys a mapping
 * numbers have none. */
static const uint8_t xinput_bit[16] = {12, 13, 14, 15, 8, 9, 5, 4, 6, 7, 0, 1, 2, 3, 16, 16};

static void check_xinput(void)
{
    Inputs in = sample();
    for (unsigned home = 0; home < 3; ++home) {
        config.global.xinput_home = home;
        for (unsigned flags = 0; flags < 32; ++flags) {
            for (unsigned bit = 0; bit < 16; ++bit) {
                /* Home is held; Menu and Mode follow the low bits. */
                uint8_t buttons[4] = {0, 0, flags * 7, 8 | (bit & 3)};
                memcpy(in.controls.buttons.bytes, buttons, 4);
                in.controls.mapped.buttons = 1u << bit;
                int16_t dx = bit & 2 ? INT16_MIN : 0, dy = bit & 4 ? INT16_MAX : 0;
                in.controls.keyboard = (KeyboardMouse){.flags = flags,
                                                       .modifiers = 7,
                                                       .keys = {9, 11, 12},
                                                       .mouse_buttons = bit & 1,
                                                       .dx = dx,
                                                       .dy = dy,
                                                       .wheel = -3,
                                                       .consumer_keys = 5,
                                                       .system_keys = 0x1234};

                uint32_t keys = 1u << xinput_bit[bit];
                if (home == 1 && !(bit & 1))
                    keys |= 1u << 10;
                uint8_t out[REPORT_SIZE] = {0x5a, 0xa5, 0xee, 0x10};
                out[4] = 1 | (flags & 0x1e);
                out[5] = keys;
                out[6] = keys >> 8;
                out[7] = buttons[2] >> 2 | (buttons[3] & 3) << 6;
                out[9] = 0x55;
                out[10] = 0xaa;
                memcpy(out + 11, in.controls.mapped.sticks, 8);
                if (flags & MOUSE) {
                    out[8] = (uint8_t)-3;
                    out[19] = bit & 1;
                    memcpy(out + 20, &dx, 2);
                    memcpy(out + 22, &dy, 2);
                    /* A button held without movement centers the sticks. */
                    if (bit & 1 && !dx && !dy)
                        memset(out + 11, 0, 8);
                }
                if (flags & KEYBOARD)
                    memcpy(out + 24, (uint8_t[]){7, 9, 11, 12}, 4);
                if (flags & CONSUMER_CONTROL)
                    out[28] = 5;
                if (flags & SYSTEM_CONTROL) {
                    out[29] = 0x34;
                    out[30] = 0x12;
                }
                expect_frame(build_xinput, &in, out);
            }
        }
    }

    /* Without a mapping there is no frame, and the buffer stays. */
    in.controls.mapped.valid = 0;
    uint8_t frame[REPORT_SIZE];
    memset(frame, '!', sizeof frame);
    assert(!build_xinput(frame, &in));
    for (unsigned i = 0; i < sizeof frame; ++i)
        assert(frame[i] == '!');
    puts("1,536 XInput frames and a missing mapping passed");
}

static void check_start_select(void)
{
    Inputs in = sample();
    unsigned cases = 0;
    for (unsigned setting = 0; setting < 3; ++setting)
        for (unsigned select = 0; select < 2; ++select)
            for (unsigned start = 0; start < 2; ++start)
                for (unsigned home = 0; home < 2; ++home)
                    for (unsigned fn = 0; fn < 2; ++fn) {
                        config.global.xinput_home = setting;
                        in.controls.buttons.mask = (select << GP_SELECT) | (start << GP_START) |
                                                   (home << GP_HOME) | (fn << GP_MENU);
                        in.controls.mapped.buttons = (select << PAD_SELECT) | (start << PAD_START);
                        uint8_t x[REPORT_SIZE], ef[REPORT_SIZE];
                        assert(build_xinput(x, &in));
                        assert(build_dinput(ef, &in));
                        assert(!!(x[5] & 0x20) == select);
                        assert(!!(x[5] & 0x10) == start);
                        assert(!!(x[6] & 4) == (setting == 1 && home && !fn));
                        assert(!!(ef[11] & 0x40) == select);
                        assert(!!(ef[12] & 2) == start);
                        assert(!!(ef[14] & 8) == home);
                        ++cases;
                    }
    printf("%u Select/Start/Home/Fn combinations passed\n", cases);
}

/* What the controls hold for one report to the display board. The mapped
 * values and the plain ones are the same, unless said otherwise. */
typedef struct {
    ConnectionMode mode;
    uint16_t keys;
    uint32_t raw;
    uint8_t lt, rt;
    bool flags, no_home, invalid;
} Pass;

static CompanionOutput companion_report(Pass pass)
{
    static const int16_t sticks[4] = {INT16_MIN, 0, INT16_MAX, -1};
    static const int16_t mapped[4] = {0, INT16_MIN, -1, INT16_MAX};
    Inputs in;
    memset(&in, 0, sizeof in);
    memcpy(in.raw.gyro, (int16_t[]){-234, 123, -456}, 6);
    memcpy(in.raw.accel, (int16_t[]){1, 2, 3}, 6);
    Controls *c = &in.controls;
    c->buttons.mask = pass.raw;
    memcpy(c->sticks, sticks, sizeof sticks);
    c->lt = c->mapped.lt = pass.lt;
    c->rt = c->mapped.rt = pass.rt;
    memcpy(c->gyro, (int16_t[]){4, 5, 6}, 6);
    memcpy(c->accel, (int16_t[]){7, 8, 9}, 6);
    c->imu_valid = 1;
    c->mapped.buttons = pass.keys;
    memcpy(c->mapped.sticks, mapped, sizeof mapped);
    c->buttons_valid = c->axes_valid = c->mapped.valid = !pass.invalid;

    status = (DeviceStatus){.mode = pass.mode, .percent = 67, .flags = pass.flags};
    config.global.xinput_home = !pass.no_home;
    display_events = 2;
    companion_reports_update(&in);
    /* A report empties the display's event queue on its way. */
    assert(display_events == (pass.invalid || pass.flags ? 2 : 0));
    assert(in.output_ready == !pass.invalid);
    return in.output;
}

static uint32_t report_buttons(const CompanionOutput *out)
{
    return out->buttons[0] | out->buttons[1] << 8 | out->buttons[2] << 16 |
           (uint32_t)out->buttons[3] << 24;
}

static void check_companion_report(void)
{
    static const ConnectionMode modes[] = {CONNECTION_BLUETOOTH, CONNECTION_SWITCH,
                                           CONNECTION_FLASHPLAY};
    static const uint8_t travel[][2] = {{0, 1}, {127, 128}, {255, 0}};
    for (unsigned i = 0; i < 3; ++i) {
        ConnectionMode mode = modes[i];
        bool raw = mode == CONNECTION_FLASHPLAY;
        CompanionOutput out = companion_report((Pass){.mode = mode, .invalid = true});
        static const CompanionOutput nothing;
        assert(!memcmp(&out, &nothing, sizeof out));

        /* While the radio chip reports link flags the sticks are centered and
         * nothing is held. */
        static const CompanionOutput neutral = {.percent = 67, .axes = {127, 127, 127, 127}};
        out = companion_report((Pass){.mode = mode, .keys = 1, .raw = 1, .lt = 9, .flags = true});
        assert(!memcmp(&out, &neutral, sizeof out));

        for (unsigned t = 0; t < 3; ++t) {
            uint8_t lt = travel[t][0], rt = travel[t][1];
            out = companion_report((Pass){.mode = mode, .lt = lt, .rt = rt});
            static const uint8_t raw_axes_out[4] = {0, 127, 255, 128};
            static const uint8_t mapped_axes_out[4] = {128, 255, 127, 0};
            assert(out.percent == 67);
            assert(!memcmp(out.axes, raw ? raw_axes_out : mapped_axes_out, 4));
            unsigned threshold = raw ? 1 : 128;
            assert(report_buttons(&out) ==
                   ((uint32_t)(lt >= threshold) << GP_LT | (uint32_t)(rt >= threshold) << GP_RT));
            assert(out.lt == lt && out.rt == rt);
            static const int16_t plain[2][3] = {{4, 5, 6}, {7, 8, 9}};
            static const int16_t turned[2][3] = {{-456, 123, 234}, {2, 1, 3}};
            assert(!memcmp(out.gyro, raw ? plain[0] : turned[0], 6));
            assert(!memcmp(out.accel, raw ? plain[1] : turned[1], 6));
        }
    }

    /* The board's bit for each mapped key. */
    static const uint8_t bits[] = {4, 5, 7, 8, 10, 11, 6, 9, 14, 15, 0, 2, 3, 1};
    for (unsigned key = 0; key < sizeof bits; ++key) {
        CompanionOutput out =
            companion_report((Pass){.mode = CONNECTION_BLUETOOTH, .keys = 1u << key});
        assert(report_buttons(&out) == 1u << bits[key]);
    }

    /* A Switch has the face buttons in pairs the other way round. */
    static const struct {
        uint8_t key, bit;
    } faces[] = {{PAD_A, GP_B}, {PAD_B, GP_A}, {PAD_X, GP_Y}, {PAD_Y, GP_X}};
    for (unsigned i = 0; i < 4; ++i) {
        CompanionOutput out =
            companion_report((Pass){.mode = CONNECTION_SWITCH, .keys = 1u << faces[i].key});
        assert(report_buttons(&out) == 1u << faces[i].bit);
    }
    CompanionOutput out = companion_report((Pass){.mode = CONNECTION_SWITCH, .keys = 5});
    assert(report_buttons(&out) == 0x120);

    /* Home goes out when the setting lets it and Menu is not held with it. */
    uint32_t home = 1u << GP_HOME, menu = 1u << GP_MENU;
    out = companion_report((Pass){.mode = CONNECTION_BLUETOOTH, .raw = home});
    assert(report_buttons(&out) == home);
    out = companion_report((Pass){.mode = CONNECTION_BLUETOOTH, .raw = home, .no_home = true});
    assert(report_buttons(&out) == 0);
    out = companion_report((Pass){.mode = CONNECTION_BLUETOOTH, .raw = home | menu});
    assert(report_buttons(&out) == menu);
    puts("Raw and mapped reports to the display board passed");
}

static void check_resolution(void)
{
    /* The code of each bit count; a small number is a code already. */
    static const uint8_t codes[16] = {2, 1, 2, 3, 4, 5, 2, 2, 1, 4, 2, 5, 3, 2, 2, 2};
    for (unsigned bits = 0; bits < 16; ++bits) {
        config.global.stick_bits = bits;
        uint8_t frame[REPORT_SIZE] = {0x5a, 0xa5, CMD_INPUT, INPUT_STICK_BITS, INPUT_ASK, 0x77};
        assert(handle_companion(frame));
        uint8_t expected[REPORT_SIZE] = {0x5a, 0xa5, 0xee, 6, codes[bits], 0x77};
        expected[REPORT_SIZE - 1] = sum(expected);
        assert(!memcmp(frame, expected, sizeof frame));

        send_resolution();
        expected[5] = 0;
        expected[REPORT_SIZE - 1] = sum(expected);
        assert(!memcmp(sent, expected, sizeof sent));
    }
    puts("The code of the stick resolution passed");
}

static Inputs legacy_pass;

/* One pass with this keyboard state. Returns the transition it is reported as. */
static LegacyKeyboard transition(KeyboardMouse keyboard)
{
    legacy_pass.controls.keyboard = keyboard;
    save_inputs(&legacy_pass);
    const LegacyReports *reports = legacy_reports();
    assert(reports->controls.buttons == 0x1234 && reports->controls.lt == 5);
    assert(!memcmp(reports->controls.sticks, legacy_pass.controls.mapped.sticks, 8));
    assert(reports->controls.rt == 6);
    assert(reports->feedback.mapped_left == 1 && reports->feedback.mapped_right == 2);
    assert(reports->feedback.left == 3 && reports->feedback.right == 4);
    return reports->keyboard;
}

static void expect_transition(KeyboardMouse keyboard, LegacyKeyboard expected)
{
    LegacyKeyboard got = transition(keyboard);
    assert(!memcmp(&got, &expected, sizeof got));
}

static KeyboardMouse mouse(uint8_t buttons)
{
    return (KeyboardMouse){.flags = MOUSE, .modifiers = 9, .mouse_buttons = buttons};
}

static void check_legacy(void)
{
    MappedControls *mapped = &legacy_pass.controls.mapped;
    *mapped = (MappedControls){.buttons = 0x1234,
                               .sticks = {-1, 2, INT16_MIN, INT16_MAX},
                               .lt = 5,
                               .rt = 6,
                               .left = 1,
                               .right = 2,
                               .valid = 1};
    legacy_pass.controls.left = 3;
    legacy_pass.controls.right = 4;

    /* Only the first changed button is an event, but the whole new mask is
     * remembered, even for a simultaneous press and release. */
    for (unsigned first = 0; first < 256; ++first) {
        transition(mouse(first));
        uint8_t before = first;
        const uint8_t next[] = {first, first ^ 0xff, first ^ 0xa0, 0, 0xff};
        for (unsigned i = 0; i < sizeof next; ++i) {
            uint8_t after = next[i], changed = before ^ after;
            uint8_t lowest = changed & -changed;
            LegacyKeyboard expected = {0};
            if (lowest) {
                expected.device = TRANSITION_MOUSE_BUTTON;
                expected.pressed = (after & lowest) != 0;
                expected.buttons.changed = lowest;
                expected.buttons.held = after;
            }
            expect_transition(mouse(after), expected);
            before = after;
        }
    }

    static const struct {
        int16_t dx, dy;
        int8_t x, y;
    } moves[] = {{INT16_MIN, INT16_MAX, -128, 127},
                 {-128, 127, -128, 127},
                 {128, -129, 127, -128},
                 {0, 0, 0, 0},
                 {0, 1, 0, 1}};
    for (unsigned i = 0; i < 5; ++i)
        expect_transition((KeyboardMouse){.dx = moves[i].dx, .dy = moves[i].dy},
                          (LegacyKeyboard){.dx = moves[i].x,
                                           .dy = moves[i].y,
                                           .moved = moves[i].dx || moves[i].dy});

    /* A key is reported while it is held and once more, released, after. */
    static const struct {
        KeyboardMouse held;
        uint8_t device;
        uint16_t usage, idle;
    } keys[] = {
        {{.flags = KEYBOARD, .modifiers = 9, .keys = {63}}, TRANSITION_KEY, 9 << 8 | 63, 9 << 8},
        {{.flags = CONSUMER_CONTROL, .consumer_keys = 0x82}, TRANSITION_CONSUMER, 0x82, 0},
        {{.flags = SYSTEM_CONTROL, .system_keys = 0x1a6}, TRANSITION_SYSTEM, 0x1a6, 0},
    };
    for (unsigned i = 0; i < 3; ++i) {
        KeyboardMouse idle = {.flags = keys[i].held.flags, .modifiers = keys[i].held.modifiers};
        LegacyKeyboard event = {.device = keys[i].device, .pressed = 1, .usage = keys[i].usage};
        expect_transition(keys[i].held, event);
        event.pressed = 0;
        expect_transition(idle, event);
        event.usage = keys[i].idle;
        expect_transition(idle, event);
    }

    /* The first device in the flags hides the others. */
    LegacyKeyboard got = transition((KeyboardMouse){.flags = GROUP_DESKTOP,
                                                    .keys = {45},
                                                    .mouse_buttons = 5,
                                                    .consumer_keys = 11,
                                                    .system_keys = 12});
    assert(got.device == TRANSITION_KEY && got.key.code == 45);

    /* Inputs without a mapping are kept, and the reports stay. */
    LegacyReports before = *legacy_reports();
    mapped->valid = 0;
    mapped->buttons = 0x4321;
    save_inputs(&legacy_pass);
    assert(!memcmp(&before, legacy_reports(), sizeof before));
    assert(latest_inputs()->controls.mapped.buttons == 0x4321);
    puts("Legacy reports, mouse buttons and key releases passed");
}

int main(void)
{
    check_dinput();
    check_xinput();
    check_start_select();
    check_companion_report();
    check_resolution();
    check_legacy();
    return 0;
}
