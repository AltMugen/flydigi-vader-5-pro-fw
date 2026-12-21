/* A user's stick and trigger calibration from start to finish, with the real
 * arithmetic of input/ built for and run on the build machine. */
#include "input/axes.h"
#include "input/calibration.h"
#include "input/calibration_session.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { REST = 15000, REACH = 9000, RELEASED = 20000, PRESSED = 5600 };

static StickRecord stored_sticks;
static GyroRecord stored_gyro;
static unsigned stick_saves, gyro_saves, cues;
static int indicator = -1;

const StickRecord *stick_record(void)
{
    return &stored_sticks;
}

const GyroRecord *gyro_record(void)
{
    return &stored_gyro;
}

void publish_gyro(const GyroRecord *record)
{
    (void)record;
}

void calibration_indicate(bool active)
{
    indicator = active;
}

void calibration_cue(void)
{
    ++cues;
}

void calibration_save_sticks(const StickRecord *record)
{
    stored_sticks = *record;
    ++stick_saves;
}

void calibration_save_gyro(const GyroRecord *record)
{
    stored_gyro = *record;
    ++gyro_saves;
}

void calibration_factory_result(FactoryStatus status, uint8_t error, uint8_t covered,
                                uint8_t centered_axes, bool gyro_ok)
{
    (void)status, (void)error, (void)covered, (void)centered_axes, (void)gyro_ok;
    assert(!"no factory run in this test");
}

static Controls controls;

/* One pass of the scheduler over the axes. */
static void pass(const RawAxes *raw, uint16_t ms)
{
    calibration_handle_requests();
    AxisOptions options = {.calibrating = calibration_active()};
    axes_update(ms, raw, &options, &controls);
    calibration_track(ms, raw);
}

/* Holds both sticks at (x, y) and both triggers at one reading. */
static void hold(int x, int y, int trigger, unsigned samples, uint16_t ms)
{
    RawAxes raw = {x, y, x, y, trigger, trigger};
    for (unsigned i = 0; i < samples; ++i)
        pass(&raw, ms);
}

static void expect_sticks(int left_x, int left_y, int right_x, int right_y, int margin)
{
    const int16_t *sticks = controls.sticks;
    int expected[4] = {left_x, left_y, right_x, right_y};
    for (unsigned i = 0; i < 4; ++i) {
        if (abs(sticks[i] - expected[i]) > margin) {
            printf("axis %u is %d, expected %d within %d\n", i, sticks[i], expected[i], margin);
            exit(1);
        }
    }
}

int main(void)
{
    calibration_init();

    /* Starting shows the indicator and gives the cue. The centre is learned
     * from sticks left alone for 2.5 s. */
    request_calibration();
    hold(REST, REST, RELEASED, 3000, 1);
    assert(calibration_active() && indicator == 1 && cues == 1);

    /* Three full circles, while both triggers travel their whole way. */
    for (unsigned step = 0; step < 3 * 360; ++step) {
        double angle = step * 3.14159265358979 / 180;
        int trigger = RELEASED - (RELEASED - PRESSED) * (int)(step % 360) / 359;
        hold(REST + (int)(REACH * cos(angle)), REST + (int)(REACH * sin(angle)), trigger, 3, 1);
    }
    hold(REST, REST, RELEASED, 100, 1);

    /* Finishing saves both records, clears the indicator and gives the cue. */
    request_calibration_end();
    hold(REST, REST, RELEASED, 1, 1);
    assert(!calibration_active() && indicator == 0 && cues == 2);
    assert(stick_saves == 1 && gyro_saves == 1);
    /* The gyro record keeps no accelerometer offset. */
    assert(stored_gyro.signature == GYRO_SIGNATURE);
    for (unsigned i = 0; i < 3; ++i)
        assert(stored_gyro.accel[i] == 0);
    assert(stored_sticks.signature == STICK_SIGNATURE && valid_stick_record(&stored_sticks));
    for (unsigned i = 0; i < 4; ++i) {
        /* The limits sit inside what the stick reached, so that the physical
         * end of travel gives full scale. */
        assert(stored_sticks.center[i] == REST);
        assert(stored_sticks.minimum[i] > REST - REACH && stored_sticks.minimum[i] < REST);
        assert(stored_sticks.maximum[i] < REST + REACH && stored_sticks.maximum[i] > REST);
    }
    assert(stored_sticks.lt_min < stored_sticks.lt_max);
    assert(stored_sticks.lt_max == RELEASED && stored_sticks.rt_max == RELEASED);

    /* At rest every axis reads zero and a released trigger reads zero. */
    hold(REST, REST, RELEASED, 300, 1);
    expect_sticks(0, 0, 0, 0, 0);
    assert(controls.lt == 0 && controls.rt == 0);

    /* The end of travel is full scale. The left stick's axes are reversed. */
    hold(REST + REACH, REST, RELEASED, 300, 1);
    expect_sticks(-INT16_MAX, 0, INT16_MAX, 0, 64);
    hold(REST, REST - REACH, RELEASED, 300, 1);
    expect_sticks(0, INT16_MAX, 0, INT16_MIN, 64);

    /* Half way to the learned limit is half scale. */
    int half = (stored_sticks.maximum[0] - REST) / 2;
    hold(REST + half, REST, RELEASED, 300, 1);
    expect_sticks(-INT16_MAX / 2, 0, INT16_MAX / 2, 0, 64);

    /* A fully pulled trigger is 255. */
    hold(REST, REST, PRESSED, 300, 1);
    assert(controls.lt == 255 && controls.rt == 255);

    /* A calibration nobody finishes ends after a minute and changes nothing:
     * sticks held aside during it, long enough to be taken for a new centre,
     * do not become the centre or the limits. */
    StickRecord before = stored_sticks;
    request_calibration();
    hold(REST + 2000, REST + 2000, RELEASED, 3000, 1);
    assert(calibration_active() && indicator == 1);
    hold(REST + 2000, REST + 2000, RELEASED, 57, 1000);
    assert(!calibration_active() && indicator == 0 && cues == 4);
    assert(stick_saves == 1 && gyro_saves == 1);
    assert(!memcmp(&before, &stored_sticks, sizeof before));
    /* Jitter suppression keeps a returning stick a few counts off zero. */
    hold(REST, REST, RELEASED, 300, 1);
    expect_sticks(0, 0, 0, 0, 64);
    hold(REST + REACH, REST, RELEASED, 300, 1);
    expect_sticks(-INT16_MAX, 0, INT16_MAX, 0, 64);
    hold(REST + half, REST, RELEASED, 300, 1);
    expect_sticks(-INT16_MAX / 2, 0, INT16_MAX / 2, 0, 64);

    puts("Stick and trigger calibration, its limits, scaling and timeout passed");
    return 0;
}
