#include "scheduler.h"
#include "lighting/indication.h"
#include "factory.h"
#include "settings.h"
#include "status.h"
#include "haptics/test.h"
#include "input/buttons.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "protocol/factory.h"

static volatile uint8_t pending;
static uint8_t operation, argument;
static volatile uint8_t motors;
static uint8_t left, right, lt, rt, mouse, menu;
static int16_t dx, dy;

void queue_test(uint8_t command, uint8_t value)
{
    operation = command;
    argument = value;
    pending = 1;
}

void queue_motor_test(uint8_t l, uint8_t r, uint8_t l_trigger, uint8_t r_trigger)
{
    left = l;
    right = r;
    lt = l_trigger;
    rt = r_trigger;
    motors = 1;
}

uint8_t read_test_mouse(uint8_t *active, int16_t *x, int16_t *y)
{
    if (active)
        *active = mouse;
    if (x)
        *x = dx;
    if (y)
        *y = dy;
    return mouse;
}

uint8_t test_mouse_active(void)
{
    return startup_stage() == STAGE_FACTORY && mouse;
}

void reset_test_mouse(void)
{
    mouse = 0;
    menu = 0;
    dx = 0;
    dy = 0;
}

void test_init(void)
{
    motor_test_init();
}

static inline void reset_test(void)
{
    pending = 0;
    motors = 0;
    left = 0;
    right = 0;
    lt = 0;
    rt = 0;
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
    if (held && !menu)
        mouse ^= 1;
    menu = held;
    dx = 0;
    dy = 0;
    if (mouse && controls->imu_valid) {
        dx = (int16_t)(controls->gyro[0] / 80);
        dy = (int16_t)(-(controls->gyro[1] / 80));
    }
}

void test_update(uint16_t elapsed, Inputs *inputs)
{
    if (pending) {
        pending = 0;
        switch (operation) {
            case FACTORY_CALIBRATE:
                if (argument == 1)
                    request_factory_calibration();
                else if (argument == 2)
                    request_factory_end();
                break;
            case FACTORY_RAW_AXES:
                set_raw_axes(argument != 0);
                break;
            case FACTORY_LED:
                test_color(argument);
                break;
            case FACTORY_RESET:
                request_reset(0xff);
                break;
            default:
                break;
        }
    }
    if (motors) {
        motors = 0;
        set_test_motors(left, right, lt, rt);
    }
    update_test_mouse(inputs);
    if (!motor_test_active()) {
        uint8_t result = 0;
        motor_test_command(0, 0, &result);
    }
    motor_test_update(elapsed);
}
