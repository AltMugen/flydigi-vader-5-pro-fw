#include "system/stage.h"
#include "display/indication.h"
#include "factory.h"
#include "settings.h"
#include "status.h"
#include "haptics/test.h"
#include "input/buttons.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "protocol/factory.h"

/* What the host's test commands leave for the next pass of test_update(),
 * and the pointer the gyro drives while the test runs. */
static struct {
    volatile uint8_t pending; /* a command waits in operation and argument */
    uint8_t operation, argument;
    volatile uint8_t motors; /* strengths wait in left, right, lt and rt */
    uint8_t left, right, lt, rt;
    uint8_t mouse; /* the gyro moves the pointer; Menu turns this on and off */
    uint8_t menu;  /* Menu was held on the last pass */
    int16_t dx, dy;
} factory;

void queue_test(uint8_t command, uint8_t value)
{
    factory.operation = command;
    factory.argument = value;
    factory.pending = 1;
}

void queue_motor_test(uint8_t l, uint8_t r, uint8_t l_trigger, uint8_t r_trigger)
{
    factory.left = l;
    factory.right = r;
    factory.lt = l_trigger;
    factory.rt = r_trigger;
    factory.motors = 1;
}

uint8_t read_test_mouse(uint8_t *active, int16_t *x, int16_t *y)
{
    if (active)
        *active = factory.mouse;
    if (x)
        *x = factory.dx;
    if (y)
        *y = factory.dy;
    return factory.mouse;
}

uint8_t test_mouse_active(void)
{
    return startup_stage() == STAGE_FACTORY && factory.mouse;
}

void reset_test_mouse(void)
{
    factory.mouse = 0;
    factory.menu = 0;
    factory.dx = 0;
    factory.dy = 0;
}

void test_init(void)
{
    motor_test_init();
}

static inline void reset_test(void)
{
    factory.pending = 0;
    factory.motors = 0;
    factory.left = 0;
    factory.right = 0;
    factory.lt = 0;
    factory.rt = 0;
    reset_test_mouse();
}

void test_begin(void)
{
    reset_test();
}

void test_end(void)
{
    uint8_t result = 0;
    reset_test();
    motor_test_command(1, 0, &result);
}

static void update_test_mouse(const Inputs *inputs)
{
    if (!inputs)
        return;
    const Controls *controls = &inputs->controls;
    uint8_t held = (controls->buttons.mask >> GP_MENU) & 1;
    if (held && !factory.menu)
        factory.mouse ^= 1;
    factory.menu = held;
    factory.dx = 0;
    factory.dy = 0;
    if (factory.mouse && controls->imu_valid) {
        factory.dx = (int16_t)(controls->gyro[0] / 80);
        factory.dy = (int16_t)(-(controls->gyro[1] / 80));
    }
}

void test_update(uint16_t elapsed, Inputs *inputs)
{
    if (factory.pending) {
        factory.pending = 0;
        switch (factory.operation) {
            case FACTORY_CALIBRATE:
                if (factory.argument == 1)
                    request_factory_calibration();
                else if (factory.argument == 2)
                    request_factory_end();
                break;
            case FACTORY_RAW_AXES:
                set_raw_axes(factory.argument != 0);
                break;
            case FACTORY_LED:
                test_color(factory.argument);
                break;
            case FACTORY_RESET:
                request_reset(0xff);
                break;
            default:
                break;
        }
    }
    if (factory.motors) {
        factory.motors = 0;
        set_test_motors(factory.left, factory.right, factory.lt, factory.rt);
    }
    update_test_mouse(inputs);
    if (!motor_test_active()) {
        uint8_t result = 0;
        motor_test_command(0, 0, &result);
    }
    motor_test_update(elapsed);
}
