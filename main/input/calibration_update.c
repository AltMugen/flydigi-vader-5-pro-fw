#include "calibration.h"
#include "inputs.h"
#include "lighting/indication.h"
#include "mapping/curves.h"
#include "protocol/log.h"
#include "protocol/signals.h"
#include "startup/ram_calls.h"
#include "system/events.h"
#include "system/settings.h"
#include <string.h>

FLASH_CALL(calibration_begin);
FLASH_CALL(calibration_cancel);
FLASH_CALL(calibration_finish);
FLASH_CALL(gyro_adjustments);
FLASH_CALL(gyro_begin);
FLASH_CALL(gyro_complete);
FLASH_CALL(gyro_end);
FLASH_CALL(gyro_load);
FLASH_CALL(gyro_offsets);
FLASH_CALL(gyro_ready);
FLASH_CALL(gyro_record);
FLASH_CALL(gyro_reset);
FLASH_CALL(gyro_take_change);
FLASH_CALL(indicate_calibration);
FLASH_CALL(memset);
FLASH_CALL(play_pulse);
FLASH_CALL(publish_gyro);
FLASH_CALL(queue_notice);
FLASH_CALL(record_event);
FLASH_CALL(settings);
FLASH_CALL(signal_factory_result);
FLASH_CALL(stick_apply_radius);
FLASH_CALL(stick_auto_center);
FLASH_CALL(stick_cancel);
FLASH_CALL(stick_center_mask);
FLASH_CALL(stick_centered);
FLASH_CALL(stick_finish);
FLASH_CALL(stick_limits);
FLASH_CALL(trace_log);
FLASH_CALL(trigger_guard_init);
FLASH_CALL(trigger_guard_update);
FLASH_CALL(trigger_limits);
FLASH_CALL(trigger_load);
FLASH_CALL(trigger_stops);
FLASH_CALL(update_record);

extern const uint8_t axis_mask[4];
extern const int16_t zero_bias[3];
extern const char log_factory_coverage[], notice_factory_begin[], notice_factory_end[];

enum {
    LEFT_TRIGGER = 1 << 4,
    RIGHT_TRIGGER = 1 << 5,
    FULL_TRAVEL = 0x3f,
    MIN_SPAN = 10000,
};

static GyroRecord learned_bias;

/* Branch weights reproduce the block order in 7.2.2.8. */
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, p)

static inline void toggle_calibration(void)
{
    if (!calibration.factory) {
        if (calibration.active == 1)
            calibration_finish();
        else
            calibration_begin();
    }
}

static inline void begin_factory(void)
{
    if (calibration.active == 1)
        calibration_cancel();
    calibration.had_bias = gyro_ready(&calibration.gyro);
    gyro_offsets(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
    toggle_calibration();
    calibration.factory = 1;
    gyro_load(&calibration.gyro, zero_bias, zero_bias);
    gyro_begin(&calibration.gyro);
    queue_notice(notice_factory_begin);
}

static inline void accept_factory(void)
{
    uint16_t lt_min, lt_max, rt_min, rt_max;
    stick_finish(&calibration.sticks);
    /* The factory path reads back the old limits before replacing them. */
    trigger_limits(&calibration.sticks, &lt_min, &lt_max, &rt_min, &rt_max);
    trigger_load(&calibration.sticks, calibration.lt_min, calibration.lt_max,
                 calibration.rt_min, calibration.rt_max);

    StickRecord record = {.signature = STICK_SIGNATURE};
    stick_limits(&calibration.sticks, record.minimum, record.maximum, record.center, NULL, NULL);
    trigger_limits(&calibration.sticks, &record.lt_min, &record.lt_max, &record.rt_min,
                   &record.rt_max);
    update_record(1, &record, sizeof record, 0);
}

static inline void end_factory(void)
{
    if (calibration.active != 1 || !calibration.factory) {
        signal_factory_result(5, 0, 0, 0, 0);
        return;
    }

    uint8_t centered[4];
    uint8_t mask = 0;
    stick_centered(&calibration.sticks, centered);
    int complete = 1;
    if ((calibration.coverage & FULL_TRAVEL) != FULL_TRAVEL)
        complete = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (centered[i])
            mask |= 1 << i;
        else
            complete = 0;
    }

    uint8_t gyro_ok = gyro_complete(&calibration.gyro);
    gyro_end(&calibration.gyro);
    uint8_t error = 0;
    if (complete && gyro_ok) {
        accept_factory();
    } else {
        stick_cancel(&calibration.sticks);
        if (calibration.had_bias)
            gyro_load(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
        else
            gyro_reset(&calibration.gyro);

        /* Error bits report missing stick or trigger travel (1) and gyro failure (2). */
        if (complete)
            error = 2;
        else
            error = EXPECT(gyro_ok, 0.56) ? 1 : 3;
    }

    calibration.factory = 0;
    calibration.active = 0;
    calibration.remaining_ms = 0;
    indicate_calibration(0);
    signal_calibration();
    record_event(6, 0, 0);
    queue_notice(notice_factory_end, error);
    signal_factory_result(0, error, calibration.coverage, mask, gyro_ok);
}

static inline void handle_requests(void)
{
    if (cal_cancel) {
        cal_cancel = 0;
        if (calibration.active)
            calibration_cancel();
    }
    if (factory_begin) {
        factory_begin = 0;
        begin_factory();
    }
    if (factory_end) {
        factory_end = 0;
        end_factory();
    }
    if (EXPECT(cal_begin, 0.35)) {
        cal_begin = 0;
        toggle_calibration();
    }
    if (EXPECT(cal_end, 0.39)) {
        cal_end = 0;
        /* Re-read the status after any begin request in this tick. */
        const volatile uint8_t *active = &calibration.active;
        if (!calibration.factory && *active)
            calibration_finish();
    }
}

static inline int trigger_position(int value, int finish, int start)
{
    enum { LOWER_MARGIN = 3400, UPPER_MARGIN = 800 };
    int low, high;
    int inverted;
    if (finish <= start) {
        low = finish;
        high = start;
        inverted = 0;
    } else {
        low = start;
        high = finish;
        inverted = 1;
    }

    int span = high - low;
    int position = 0;
    if (EXPECT(span <= LOWER_MARGIN + UPPER_MARGIN, 0.30)) {
        /* Overlapping margins leave only the midpoint as a switch. */
        if (value < (low + high) / 2)
            return inverted ? 255 : 0;
        return inverted ? 0 : 255;
    }

    span -= LOWER_MARGIN + UPPER_MARGIN;
    if (value < low)
        value = low;
    if (value > high)
        value = high;
    int travel = value - low - LOWER_MARGIN;
    if (travel > 0)
        position = EXPECT(travel >= span, 0.51) ? 255 : (unsigned)travel * 255 / span;
    return inverted ? 255 - position : position;
}

static inline int16_t invert_axis(int16_t value)
{
    return value == INT16_MIN ? INT16_MAX : -value;
}

static inline void process_axes(Inputs *inputs, uint16_t ms)
{
    Controls *out = &inputs->controls;
    int16_t sticks[4] = {inputs->axes.lx, inputs->axes.ly, inputs->axes.rx, inputs->axes.ry};
    int16_t filtered[4] = {0};
    uint8_t idle[2] = {1, 1};

    if (calibration.active == 1) {
        if (calibration.lt_min > inputs->axes.lt)
            calibration.lt_min = inputs->axes.lt;
        if (calibration.lt_max < inputs->axes.lt)
            calibration.lt_max = inputs->axes.lt;
        if (calibration.rt_min > inputs->axes.rt)
            calibration.rt_min = inputs->axes.rt;
        if (calibration.rt_max < inputs->axes.rt)
            calibration.rt_max = inputs->axes.rt;
    }

    uint16_t lt_min, lt_max, rt_min, rt_max;
    trigger_limits(&calibration.sticks, &lt_min, &lt_max, &rt_min, &rt_max);
    uint8_t lt = trigger_position(inputs->axes.lt, lt_max, lt_min);
    uint8_t rt = trigger_position(inputs->axes.rt, rt_max, rt_min);
    TriggerValues triggers = trigger_stops(&calibration.stops, out->buttons.lt, lt,
                                          out->buttons.rt, rt);
    inputs->left_analog = triggers.left_analog;
    inputs->right_analog = triggers.right_analog;
    out->lt = triggers.left;
    out->rt = triggers.right;

    if (!calibration.active) {
        trigger_guard_update(&calibration.guard, sticks, out->lt, out->rt, inputs->left_analog,
                             inputs->right_analog, ms, idle);
        stick_center_mask(&calibration.sticks, (!idle[0]) | (!idle[1] << 1));
    } else {
        trigger_guard_init(&calibration.guard);
        stick_center_mask(&calibration.sticks, 0);
    }

    stick_auto_center(&calibration.sticks, settings()->global.auto_center);
    ram_process_sticks(&calibration.sticks, sticks, filtered, ms);
    if (EXPECT(!calibration.active, 0.56)) {
        stick_apply_radius(curves.left.options.clamp, curves.right.options.clamp, filtered);
        if (inputs->left_analog)
            compensate_left(out->lt, filtered, filtered + 1);
        if (inputs->right_analog)
            compensate_right(out->rt, filtered + 2, filtered + 3);
    }

    out->sticks[0] = invert_axis(filtered[0]);
    out->sticks[1] = invert_axis(filtered[1]);
    out->sticks[2] = filtered[2];
    out->sticks[3] = filtered[3];
    out->axes_valid = 1;
}

static inline void store_bias(void)
{
    const GyroRecord *old = gyro_record();
    memset(&learned_bias, 0, sizeof learned_bias);
    learned_bias.signature = GYRO_SIGNATURE;
    gyro_offsets(&calibration.gyro, learned_bias.bias, learned_bias.accel);
    if (old->signature == GYRO_SIGNATURE) {
        learned_bias.revision = old->revision;
        if (learned_bias.revision != UINT16_MAX)
            ++learned_bias.revision;
    } else {
        learned_bias.revision = 1;
    }
    update_record(2, &learned_bias, sizeof learned_bias, 0);
}

static inline uint8_t process_motion(Inputs *inputs, uint16_t ms)
{
    int16_t gyro[3], accel[3], out_gyro[3], out_accel[3];
    for (unsigned i = 0; i < 3; ++i)
        gyro[i] = inputs->gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        accel[i] = inputs->accel[i];

    gyro_process(&calibration.gyro, gyro, accel, out_gyro, out_accel, ms);
    if (EXPECT(gyro_take_change(&calibration.gyro), 0.70) && !calibration.gyro_saved) {
        calibration.gyro_saved = 1;
        store_bias();
    }

    GyroRecord record = {0};
    record.signature = gyro_ready(&calibration.gyro) ? GYRO_SIGNATURE : 0;
    record.revision = gyro_adjustments(&calibration.gyro);
    gyro_offsets(&calibration.gyro, record.bias, record.accel);
    publish_gyro(&record);

    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.gyro[i] = out_gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.accel[i] = out_accel[i];
    return gyro_ready(&calibration.gyro);
}

static inline uint16_t axis_distance(int16_t value)
{
    uint16_t magnitude = value;
    if (value < 0)
        magnitude = -magnitude;
    return magnitude;
}

static inline int detect_activity(const Controls *out)
{
    if (out->buttons_valid) {
        uint32_t buttons = out->buttons.mask;
        if (!calibration.buttons_seen || buttons != calibration.previous_buttons) {
            calibration.previous_buttons = buttons;
            calibration.buttons_seen = 1;
            return 1;
        }
    }
    if (out->axes_valid) {
        if (axis_distance(out->sticks[0]) > 24576 ||
            axis_distance(out->sticks[1]) > 24576 ||
            axis_distance(out->sticks[2]) > 24576 ||
            axis_distance(out->sticks[3]) > 24576)
            return 1;
    }
    return 0;
}

static inline void update_coverage(uint16_t ms)
{
    if (EXPECT(calibration.remaining_ms <= ms, 0.21)) {
        calibration_cancel();
        return;
    }
    calibration.remaining_ms -= ms;

    uint8_t coverage = calibration.coverage;
    int32_t low[4], high[4];
    stick_limits(&calibration.sticks, NULL, NULL, NULL, low, high);
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t bit = axis_mask[i];
        if (EXPECT(coverage & bit, 0.48))
            continue;
        if (EXPECT(high[i] <= low[i], 0.52))
            continue;
        if (high[i] - low[i] >= MIN_SPAN)
            coverage |= bit;
    }

    if (EXPECT(!(coverage & LEFT_TRIGGER), 0.74) &&
        EXPECT(calibration.lt_max > calibration.lt_min, 0.23) &&
        (unsigned)(calibration.lt_max - calibration.lt_min) >= MIN_SPAN)
        coverage |= LEFT_TRIGGER;
    if (EXPECT(!(coverage & RIGHT_TRIGGER), 0.74) &&
        EXPECT(calibration.rt_max > calibration.rt_min, 0.23) &&
        (unsigned)(calibration.rt_max - calibration.rt_min) >= MIN_SPAN)
        coverage |= RIGHT_TRIGGER;
    calibration.coverage = coverage;

    uint8_t centered[4];
    stick_centered(&calibration.sticks, centered);
    for (unsigned i = 0; i < 4; ++i) {
        if (centered[i] && EXPECT(!calibration.center_logged[i], 0.17)) {
            int32_t center[4];
            stick_limits(&calibration.sticks, NULL, NULL, center, NULL, NULL);
            trace_log(log_factory_coverage, i, center[i]);
            calibration.center_logged[i] = 1;
        }
    }
}

void process_calibration(uint16_t ms, Inputs *inputs)
{
    handle_requests();
    if (!ms)
        ms = 1;

    if (inputs) {
        if (EXPECT(inputs->axes_valid, 0.75))
            process_axes(inputs, ms);
        inputs->controls.imu_valid =
            EXPECT(inputs->imu_valid, 0.42) ? process_motion(inputs, ms) : 0;
        inputs->changed = detect_activity(&inputs->controls);
    }

    if (EXPECT(calibration.active == 1, 0.45))
        update_coverage(ms);
}
