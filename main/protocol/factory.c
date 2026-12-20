#include "system/scheduler.h"
#include "factory.h"
#include "command.h"
#include "transport.h"
#include "log.h"
#include "input/calibration.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/status.h"
#include <stddef.h>

static uint8_t raw_axes, model_command;

static int change_model(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size != 1) {
        build_reply(CMD_MODEL, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (model_command || model_pending()) {
        build_reply(CMD_MODEL, 5, NULL, 0, reply);
        return REPORT_SIZE;
    }
    model_command = CMD_MODEL;
    request_model(data[0]);
    return 0;
}

static int test_error(uint8_t *reply, uint8_t status)
{
    build_reply(CMD_FACTORY, status, NULL, 0, reply);
    return REPORT_SIZE;
}

static int test_reply(uint8_t *reply, uint8_t op, uint8_t value)
{
    uint8_t result[2] = {op, value};
    build_reply(CMD_FACTORY, 0, result, sizeof(result), reply);
    return REPORT_SIZE;
}

static int factory_command(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return test_error(reply, 2);
    uint8_t op = data[0];
    uint8_t length = size - 1;
    uint8_t value = length ? data[1] : 0;
    switch (op) {
        case FACTORY_ENTER:
            set_startup_stage(STAGE_FACTORY);
            trace_log("mbx U FA enter");
            return test_reply(reply, op, 0);
        case FACTORY_EXIT:
            if (model_command)
                return test_error(reply, 5);
            raw_axes = 0;
            request_calibration_cancel();
            reset_test_mouse();
            set_startup_stage(STAGE_NORMAL);
            trace_log("mbx U FA exit");
            return test_reply(reply, op, 0);
        case FACTORY_CALIBRATE:
            if (!length)
                return test_error(reply, 2);
            if (value != 1 && value != 2)
                return test_error(reply, 1);
            if (startup_stage() != STAGE_FACTORY)
                return test_error(reply, 5);
            queue_test(op, value);
            if (value == 2)
                return 0;
            return test_reply(reply, op, value);
        case FACTORY_LED:
        case FACTORY_RAW_AXES:
            if (!length)
                return test_error(reply, 2);
            if (op == FACTORY_LED && value > 4)
                return test_error(reply, 1);
            queue_test(op, value);
            return test_reply(reply, op, value);
        case FACTORY_RESET:
            queue_test(op, 0);
            return test_reply(reply, op, 0);
        case FACTORY_MODEL:
            if (size != 2)
                return test_error(reply, 2);
            if (startup_stage() != STAGE_FACTORY || model_command || model_pending())
                return test_error(reply, 5);
            model_command = CMD_FACTORY;
            request_model(value);
            return 0;
        case FACTORY_MOTORS:
            if (length < 4)
                return test_error(reply, 2);
            queue_motor_test(value, data[2], data[3], data[4]);
            return 0;
        default:
            return test_error(reply, 3);
    }
}

void register_test_commands(void)
{
    register_command(CMD_FACTORY, factory_command);
    register_command(CMD_MODEL, change_model);
}

uint8_t raw_axes_enabled(void)
{
    return raw_axes;
}

void set_raw_axes(uint8_t enabled)
{
    raw_axes = enabled != 0;
}

void send_model_result(void)
{
    if (!model_command)
        return;
    const ModelChange *change = model_change();
    if (change->state == ID_QUEUED || change->state == ID_WRITING)
        return;
    uint8_t reply[REPORT_SIZE];
    if (change->state == ID_SAVED) {
        if (model_command == CMD_FACTORY) {
            uint8_t data[2] = {FACTORY_MODEL, change->model};
            build_reply(CMD_FACTORY, 0, data, sizeof(data), reply);
        } else {
            build_reply(CMD_MODEL, 0, &change->model, 1, reply);
        }
    } else {
        build_reply(model_command, 4, NULL, 0, reply);
    }
    if (send_capacity(0) <= 0)
        return;
    if (post_frame(0, reply, 1))
        model_command = 0;
}
