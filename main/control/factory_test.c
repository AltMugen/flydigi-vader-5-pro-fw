#include "control/factory_test.h"
#include "display/indication.h"
#include "haptics/motor_test.h"
#include "input/calibration_session.h"
#include "system/change_queue.h"
#include "system/factory.h"

void factory_init(void)
{
    motor_test_init();
}

void factory_enter(void)
{
    factory_clear_queued();
}

void factory_exit(void)
{
    factory_clear_queued();
    motor_test_command(MOTOR_TEST_END);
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
    FactoryCommand command;
    uint8_t argument;
    if (factory_take_command(&command, &argument))
        run_command(command, argument);
    FactoryMotors motors;
    if (factory_take_motors(&motors))
        motor_test_drive(motors.left, motors.right, motors.lt, motors.rt);
    factory_mouse_update(&inputs->controls);
    if (!motor_test_active())
        motor_test_command(MOTOR_TEST_BEGIN);
    motor_test_update(elapsed);
}
