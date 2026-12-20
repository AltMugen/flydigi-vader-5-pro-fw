#include "system/factory.h"
#include "display/indication.h"
#include "haptics/motor_test.h"
#include "base/buttons.h"
#include "input/calibration_session.h"
#include "system/change_queue.h"
#include "system/stage.h"

enum {
    /* Gyro counts for one step of the pointer. */
    GYRO_PER_STEP = 80,
};

/* What the host's test commands leave for the next pass of factory_update(),
 * and the pointer the gyro drives while the test runs. */
static struct {
    volatile bool pending; /* a command waits in command and argument */
    FactoryCommand command;
    uint8_t argument;
    volatile bool motors; /* strengths wait in left, right, lt and rt */
    uint8_t left, right, lt, rt;
    bool mouse; /* the gyro moves the pointer; Menu turns this on and off */
    bool menu;  /* Menu was held on the last pass */
    int16_t dx, dy;
    bool raw_axes; /* the reports carry the axes as they were measured */
} factory;

void factory_queue_command(FactoryCommand command, uint8_t value)
{
    factory.command = command;
    factory.argument = value;
    factory.pending = true;
}

void factory_queue_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    factory.left = left;
    factory.right = right;
    factory.lt = lt;
    factory.rt = rt;
    factory.motors = true;
}

bool factory_mouse_read(bool *active, int16_t *x, int16_t *y)
{
    if (active)
        *active = factory.mouse;
    if (x)
        *x = factory.dx;
    if (y)
        *y = factory.dy;
    return factory.mouse;
}

bool factory_mouse_active(void)
{
    return startup_stage() == STAGE_FACTORY && factory.mouse;
}

void factory_mouse_reset(void)
{
    factory.mouse = false;
    factory.menu = false;
    factory.dx = 0;
    factory.dy = 0;
}

bool factory_raw_axes(void)
{
    return factory.raw_axes;
}

void factory_set_raw_axes(bool enabled)
{
    factory.raw_axes = enabled;
}

void factory_init(void)
{
    motor_test_init();
}

static inline void clear_queued(void)
{
    factory.pending = false;
    factory.motors = false;
    factory.left = 0;
    factory.right = 0;
    factory.lt = 0;
    factory.rt = 0;
    factory_mouse_reset();
}

void factory_enter(void)
{
    clear_queued();
}

void factory_exit(void)
{
    clear_queued();
    motor_test_command(MOTOR_TEST_END, 0);
}

static void update_mouse(const Inputs *inputs)
{
    if (!inputs)
        return;
    const Controls *controls = &inputs->controls;
    bool held = (controls->buttons.mask >> GP_MENU) & 1;
    if (held && !factory.menu)
        factory.mouse = !factory.mouse;
    factory.menu = held;
    factory.dx = 0;
    factory.dy = 0;
    if (factory.mouse && controls->imu_valid) {
        factory.dx = (int16_t)(controls->gyro[0] / GYRO_PER_STEP);
        factory.dy = (int16_t)(-(controls->gyro[1] / GYRO_PER_STEP));
    }
}

static void run_command(FactoryCommand command, uint8_t argument)
{
    switch (command) {
        case FACTORY_CALIBRATE:
            if (argument == CALIBRATION_BEGIN)
                request_factory_calibration();
            else if (argument == CALIBRATION_END)
                request_factory_end();
            break;
        case FACTORY_RAW_AXES:
            factory_set_raw_axes(argument != 0);
            break;
        case FACTORY_LED:
            test_color(argument);
            break;
        case FACTORY_RESET:
            request_reset(RESET_WITH_CALIBRATION);
            break;
        default:
            break;
    }
}

void factory_update(uint16_t elapsed, Inputs *inputs)
{
    if (factory.pending) {
        factory.pending = false;
        run_command(factory.command, factory.argument);
    }
    if (factory.motors) {
        factory.motors = false;
        motor_test_drive(factory.left, factory.right, factory.lt, factory.rt);
    }
    update_mouse(inputs);
    if (!motor_test_active())
        motor_test_command(MOTOR_TEST_BEGIN, 0);
    motor_test_update(elapsed);
}
