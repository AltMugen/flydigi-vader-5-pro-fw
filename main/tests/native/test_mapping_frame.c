/* What mapping.c puts between the controller's frame and the mapping engine:
 * the input the engine sees, what becomes of its result, the reports of the
 * keyboard and the mouse and the choice of the rumble. The engine itself is
 * replaced by one that notes its input and gives a set answer. */
#include "base/buttons.h"
#include "mapping/engine.h"
#include "mapping/mapping.h"
#include "base/haptic_source.h"
#include "mapping/pad_keys.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The profile cache is linked but not used. */
uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    (void)index, (void)out, (void)capacity;
    return 0;
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    (void)index, (void)data, (void)size;
    return true;
}

static MappingInput seen;
static uint16_t seen_elapsed;
static FrameResult answer;
static MappingStatus answer_status;

MappingStatus __wrap_engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed);
MappingStatus __wrap_engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    static const FrameResult empty;
    assert(!memcmp(out, &empty, sizeof empty));
    seen = *input;
    seen_elapsed = elapsed;
    *out = answer;
    return answer_status;
}

MappingStatus __wrap_engine_load(const uint8_t *data, uint32_t size);
MappingStatus __wrap_engine_load(const uint8_t *data, uint32_t size)
{
    (void)data, (void)size;
    return MAPPING_OK;
}

static Controls controls;

/* One sample. The report starts from leftovers that must not show. */
static void apply(void)
{
    memset(&controls.keyboard, 0xcc, sizeof controls.keyboard);
    assert(mapping_apply(&controls, 0) == answer_status);
    assert(seen_elapsed == 1); /* no time counts as one millisecond */
}

static void expect_report(KeyboardMouse expected)
{
    apply();
    assert(!memcmp(&controls.keyboard, &expected, sizeof expected));
}

/* The bit of Controls.buttons behind each digital key of the engine. */
static const uint8_t button_order[DIGITAL_KEYS] = {4, 5, 7, 8,  10, 11, 6,  9,  14, 15, 0,
                                                   2, 3, 1, 16, 17, 18, 19, 20, 21, 22, 23};

static void check_buttons(void)
{
    /* The engine refuses, and what it left last stays. */
    answer_status = MAPPING_REFUSED;
    MappedControls before;
    memset(&controls.mapped, 0xcc, sizeof controls.mapped);
    memcpy(&before, &controls.mapped, sizeof before);
    for (unsigned bit = 0; bit < 32; ++bit) {
        uint32_t expected = 0;
        for (unsigned key = 0; key < DIGITAL_KEYS; ++key)
            if (button_order[key] == bit)
                expected = 1u << key;
        controls.buttons.mask = 1u << bit;
        expect_report((KeyboardMouse){0xcc,
                                      0xcc,
                                      {0xcc, 0xcc, 0xcc},
                                      0xcc,
                                      (int16_t)0xcccc,
                                      (int16_t)0xcccc,
                                      (int8_t)0xcc,
                                      0xcc,
                                      {0xcccc}});
        assert(seen.buttons == expected);
        assert(!memcmp(&controls.mapped, &before, sizeof before));
    }
    answer_status = MAPPING_OK;
    controls.buttons.mask = 0;
}

static void expect_mapped(uint16_t lt, uint16_t rt)
{
    const MappedControls *mapped = &controls.mapped;
    assert(mapped->buttons == answer.buttons);
    assert(!memcmp(mapped->sticks, answer.sticks, sizeof mapped->sticks));
    assert(mapped->lt == lt >> 2 && mapped->rt == rt >> 2);
    assert(mapped->left == 17 && mapped->right == 18);
    assert(mapped->status[0] == 19 && mapped->status[1] == 20 && mapped->valid == 1);
}

static void check_axes(void)
{
    static const int16_t sticks[4] = {-32768, 32767, 50, -40};
    static const int16_t gyro[3] = {1, 2, 3}, accel[3] = {-4, -5, -6};
    controls = (Controls){.axes_valid = 1,
                          .imu_valid = 1,
                          .left = 10,
                          .right = 11,
                          .local_left = 12,
                          .local_right = 13};
    memcpy(controls.sticks, sticks, sizeof sticks);
    memcpy(controls.gyro, gyro, sizeof gyro);
    memcpy(controls.accel, accel, sizeof accel);
    answer = (FrameResult){
        .sticks = {5, 6, -7, -8}, .buttons = 0x55aa, .extra.feedback = {17, 18, 19, 20}};
    for (unsigned output = 0; output < 1024; ++output) {
        uint8_t travel = output;
        controls.lt = travel;
        controls.rt = 255 - travel;
        answer.lt = output;
        answer.rt = 1023 - output;
        assert(mapping_apply(&controls, 7) == MAPPING_OK && seen_elapsed == 7);
        assert(!memcmp(seen.sticks, sticks, sizeof sticks));
        assert(seen.lt == (travel == 255 ? 1023 : travel * 4));
        assert(seen.rt == (travel == 0 ? 1023 : (255 - travel) * 4));
        assert(!memcmp(seen.gyro, gyro, sizeof gyro) && !memcmp(seen.accel, accel, sizeof accel));
        assert(seen.left == 10 && seen.right == 11);
        assert(seen.local_left == 12 && seen.local_right == 13);
        expect_mapped(output, 1023 - output);
    }

    /* What was not measured reads as zero. The rumble is not a measurement. */
    controls.axes_valid = controls.imu_valid = 0;
    apply();
    static const MappingInput none = {.left = 10, .right = 11, .local_left = 12, .local_right = 13};
    assert(!memcmp(&seen, &none, sizeof none));
    puts("Button order, 8-bit triggers, motion data and engine errors passed");
}

static void check_reports(void)
{
    /* Four keys of which three fit, Shift, packed mouse buttons, a system key
     * and movement from both sources. */
    answer = (FrameResult){0};
    HeldOutputs *held = &answer.extra;
    held->keyboard = (KeyboardResult){{4, 5, 6, 7}, 4, 2};
    held->mouse.raw_buttons[0] = 0x96;
    held->mouse.dx = 90;
    held->mouse.dy = -80;
    held->mouse.wheel = 70;
    held->media.code = 103;
    held->analog.move_x = 60;
    held->analog.move_y = -70;
    held->analog.scroll = 80;
    held->has_keyboard = held->has_mouse = held->has_media = held->has_analog = true;
    expect_report((KeyboardMouse){
        KEYBOARD | MOUSE | SYSTEM_CONTROL, 2, {4, 5, 6}, 0x16, 150, -150, 127, 0, {8}});

    /* A release sends one empty report for each previously active class. */
    answer = (FrameResult){0};
    expect_report((KeyboardMouse){.flags = KEYBOARD | MOUSE | SYSTEM_CONTROL});
    expect_report((KeyboardMouse){0});

    /* The radio sends the consumer and system groups as HID reports 4 and 5. */
    for (unsigned code = 0; code < 113; code = code == 12 ? 100 : code + 1) {
        KeyboardMouse report = {0};
        if (code < 8) {
            report.flags = CONSUMER_CONTROL;
            report.consumer_keys = 1u << code;
        } else {
            report.flags = SYSTEM_CONTROL;
            report.system_keys = 1u << code % 100;
        }
        answer.extra.media.code = code;
        answer.extra.has_media = true;
        expect_report(report);
        answer.extra.has_media = false;
        expect_report((KeyboardMouse){.flags = report.flags});
        expect_report((KeyboardMouse){0});
    }
    puts("Keyboard, mouse and media reports and their releases passed");
}

static void check_feedback(void)
{
    static const uint8_t levels[][2] = {{0, 0}, {0, 7}, {12, 0}, {100, 200}};
    static const uint8_t record[16];
    answer = (FrameResult){.extra.feedback = {0x23, 0x42, 0, 0}};
    mapping_enqueue(0, record, sizeof record);
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t left = levels[i / 2][0], right = levels[i / 2][1];
        bool remote = i % 2;
        Feedback feedback = {.left = left, .right = right, .active = 0xcc};
        CompanionInput companion = {.feedback = {right, left}, .feedback_enabled = remote};
        mapping_update(1, &companion, &feedback, &controls, HAPTIC_SOURCE_AUTO);
        uint8_t a = remote ? right : left, b = remote ? left : right;
        assert(feedback.active == (a || b));
        assert(controls.left == a && controls.right == b);
        assert(controls.local_left == (remote ? 0 : a) && controls.local_right == (remote ? 0 : b));
        assert(seen.left == a && seen.right == b);
        assert(controls.mapped.left == (a ? 0x23 : 0) && controls.mapped.right == (b ? 0x42 : 0));
    }

    /* The triggers' own levels take the place of the grips' for the trigger
     * motors, and a level of 0 stops a motor whatever its curve answers. */
    static const uint8_t own[][2] = {{0, 0}, {0, 9}, {30, 0}, {40, 50}};
    answer = (FrameResult){.extra.feedback = {0x23, 0x42, 0x55, 0x66}};
    for (unsigned i = 0; i < 16; ++i) {
        uint8_t lt = own[i / 4][0], rt = own[i / 4][1];
        bool remote = i % 2, direct = i / 2 % 2;
        Feedback feedback = {100, 200, 0xcc, lt, rt, direct};
        CompanionInput companion = {.feedback = {1, 2}, .feedback_enabled = remote};
        mapping_update(1, &companion, &feedback, &controls, HAPTIC_SOURCE_AUTO);
        uint8_t left = remote ? 0 : direct ? lt : 100, right = remote ? 0 : direct ? rt : 200;
        assert(feedback.active == 1 && feedback.lt == lt && feedback.rt == rt);
        assert(controls.left == (remote ? 1 : 100) && controls.right == (remote ? 2 : 200));
        assert(controls.local_left == left && controls.local_right == right);
        bool stopped = direct && !remote;
        assert(controls.mapped.status[0] == (stopped && !lt ? 0 : 0x55));
        assert(controls.mapped.status[1] == (stopped && !rt ? 0 : 0x66));
    }
    for (unsigned policy = 0; policy <= HAPTIC_SOURCE_OFF; ++policy) {
        for (unsigned direct = 0; direct < 2; ++direct) {
            Feedback f = {100, 200, 0xcc, 0, 50, direct};
            CompanionInput ci = {0};
            mapping_update(1, &ci, &f, &controls, policy);
            TriggerSource source = trigger_source(policy, direct);
            assert(f.direct == (source == TRIGGER_SOURCE_DIRECT));
            assert(controls.local_left == (source == TRIGGER_SOURCE_MIRROR ? 100 : 0));
            assert(controls.local_right == (source == TRIGGER_SOURCE_MIRROR   ? 200
                                            : source == TRIGGER_SOURCE_DIRECT ? 50
                                                                              : 0));
            if (source != TRIGGER_SOURCE_MIRROR)
                assert(controls.mapped.status[LEFT] == 0);
            if (source == TRIGGER_SOURCE_SILENT)
                assert(controls.mapped.status[RIGHT] == 0);
            assert(controls.mapped.left == 0x23 && controls.mapped.right == 0x42);
        }
    }
    puts("Local and companion feedback selection, including independent mute and the "
         "triggers' own levels, passed");
}

int main(void)
{
    check_buttons();
    check_axes();
    check_reports();
    check_feedback();
    return 0;
}
