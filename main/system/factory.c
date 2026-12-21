#include "system/factory.h"
#include "base/buttons.h"
#include "system/stage.h"

enum {
    /* Gyro counts for one step of the pointer. */
    GYRO_PER_STEP = 80,
};

/* What the host's test commands leave for the next pass of factory_update(),
 * and the pointer the gyro drives while the test runs. */
static struct {
    bool pending; /* a command waits in command and argument */
    FactoryCommand command;
    uint8_t argument;
    bool motors_pending; /* strengths wait in motors */
    FactoryMotors motors;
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

bool factory_take_command(FactoryCommand *command, uint8_t *value)
{
    if (!factory.pending)
        return false;
    factory.pending = false;
    *command = factory.command;
    *value = factory.argument;
    return true;
}

void factory_queue_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    factory.motors = (FactoryMotors){left, right, lt, rt};
    factory.motors_pending = true;
}

bool factory_take_motors(FactoryMotors *motors)
{
    if (!factory.motors_pending)
        return false;
    factory.motors_pending = false;
    *motors = factory.motors;
    return true;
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

void factory_mouse_update(const Controls *controls)
{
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

bool factory_raw_axes(void)
{
    return factory.raw_axes;
}

void factory_set_raw_axes(bool enabled)
{
    factory.raw_axes = enabled;
}

void factory_clear_queued(void)
{
    factory.pending = false;
    factory.motors_pending = false;
    factory_mouse_reset();
}
