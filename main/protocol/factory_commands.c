#include "protocol/factory_commands.h"
#include "input/calibration.h"
#include "protocol/command.h"
#include "protocol/trace.h"
#include "protocol/transport.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/stage.h"
#include "system/status.h"
#include <stdbool.h>
#include <stddef.h>

static struct {
    bool raw_axes; /* the reports carry the axes as they were measured */
    /* The command that started the model change under way and still waits
     * for its reply, CMD_MODEL or CMD_FACTORY; 0 when none does. */
    uint8_t model_command;
} factory_commands;

static int change_model(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size != 1)
        return reply_status(CMD_MODEL, REPLY_BAD_LENGTH, reply);
    if (factory_commands.model_command || model_pending())
        return reply_status(CMD_MODEL, REPLY_UNAVAILABLE, reply);
    factory_commands.model_command = CMD_MODEL;
    request_model(data[0]);
    return 0;
}

static int test_error(uint8_t *reply, ReplyStatus status)
{
    return reply_status(CMD_FACTORY, status, reply);
}

static int test_reply(uint8_t *reply, uint8_t op, uint8_t value)
{
    uint8_t result[2] = {op, value};
    return reply_data(CMD_FACTORY, result, sizeof(result), reply);
}

static int factory_command(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return test_error(reply, REPLY_BAD_LENGTH);
    uint8_t op = data[0];
    uint8_t length = size - 1;
    uint8_t value = length ? data[1] : 0;
    switch (op) {
        case FACTORY_ENTER:
            set_startup_stage(STAGE_FACTORY);
            trace_log("mbx U FA enter");
            return test_reply(reply, op, 0);
        case FACTORY_EXIT:
            if (factory_commands.model_command)
                return test_error(reply, REPLY_UNAVAILABLE);
            factory_commands.raw_axes = false;
            request_calibration_cancel();
            factory_mouse_reset();
            set_startup_stage(STAGE_NORMAL);
            trace_log("mbx U FA exit");
            return test_reply(reply, op, 0);
        case FACTORY_CALIBRATE:
            if (!length)
                return test_error(reply, REPLY_BAD_LENGTH);
            if (value != 1 && value != 2)
                return test_error(reply, REPLY_BAD_VALUE);
            if (startup_stage() != STAGE_FACTORY)
                return test_error(reply, REPLY_UNAVAILABLE);
            factory_queue_command(op, value);
            if (value == 2)
                return 0;
            return test_reply(reply, op, value);
        case FACTORY_LED:
        case FACTORY_RAW_AXES:
            if (!length)
                return test_error(reply, REPLY_BAD_LENGTH);
            if (op == FACTORY_LED && value > 4)
                return test_error(reply, REPLY_BAD_VALUE);
            factory_queue_command(op, value);
            return test_reply(reply, op, value);
        case FACTORY_RESET:
            factory_queue_command(op, 0);
            return test_reply(reply, op, 0);
        case FACTORY_MODEL:
            if (size != 2)
                return test_error(reply, REPLY_BAD_LENGTH);
            if (startup_stage() != STAGE_FACTORY || factory_commands.model_command ||
                model_pending())
                return test_error(reply, REPLY_UNAVAILABLE);
            factory_commands.model_command = CMD_FACTORY;
            request_model(value);
            return 0;
        case FACTORY_MOTORS:
            if (length < 4)
                return test_error(reply, REPLY_BAD_LENGTH);
            factory_queue_motors(value, data[2], data[3], data[4]);
            return 0;
        default:
            return test_error(reply, REPLY_UNKNOWN);
    }
}

void register_test_commands(void)
{
    register_command(CMD_FACTORY, factory_command);
    register_command(CMD_MODEL, change_model);
}

bool raw_axes_enabled(void)
{
    return factory_commands.raw_axes;
}

void set_raw_axes(bool enabled)
{
    factory_commands.raw_axes = enabled;
}

void send_model_result(void)
{
    if (!factory_commands.model_command)
        return;
    const ModelChange *change = model_change();
    if (change->state == ID_QUEUED || change->state == ID_WRITING)
        return;
    uint8_t reply[REPORT_SIZE];
    if (change->state == ID_SAVED) {
        if (factory_commands.model_command == CMD_FACTORY) {
            uint8_t data[2] = {FACTORY_MODEL, change->model};
            build_reply(CMD_FACTORY, REPLY_OK, data, sizeof(data), reply);
        } else {
            build_reply(CMD_MODEL, REPLY_OK, &change->model, 1, reply);
        }
    } else {
        build_reply(factory_commands.model_command, REPLY_FAILED, NULL, 0, reply);
    }
    if (send_capacity(0) <= 0)
        return;
    if (post_frame(0, reply, 1))
        factory_commands.model_command = 0;
}
