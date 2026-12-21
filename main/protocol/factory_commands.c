#include "protocol/factory_commands.h"
#include "base/trace.h"
#include "base/wire.h"
#include "input/calibration_session.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "protocol/transport.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/modes.h"
#include "system/stage.h"
#include <stdbool.h>
#include <stddef.h>

/* The payload of FACTORY_MOTORS. */
typedef struct __attribute__((packed)) {
    uint8_t op;
    uint8_t left, right, lt, rt;
} MotorsRequest;

_Static_assert(sizeof(MotorsRequest) == 5, "factory motors request");

enum { LAST_TEST_COLOR = 4 }; /* the largest value of FACTORY_LED */

static struct {
    /* The command that started the model change under way and still waits
     * for its reply, CMD_MODEL or CMD_FACTORY; 0 when none does. */
    uint8_t model_command;
} factory_commands;

int change_model(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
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

static int leave_factory(uint8_t *reply)
{
    if (factory_commands.model_command)
        return test_error(reply, REPLY_UNAVAILABLE);
    factory_set_raw_axes(false);
    request_calibration_cancel();
    factory_mouse_reset();
    set_startup_stage(STAGE_NORMAL);
    trace_log("mbx U FA exit");
    return test_reply(reply, FACTORY_EXIT, 0);
}

static int calibrate(uint8_t length, uint8_t value, uint8_t *reply)
{
    if (!length)
        return test_error(reply, REPLY_BAD_LENGTH);
    if (value != CALIBRATION_BEGIN && value != CALIBRATION_END)
        return test_error(reply, REPLY_BAD_VALUE);
    if (startup_stage() != STAGE_FACTORY)
        return test_error(reply, REPLY_UNAVAILABLE);
    factory_queue_command(FACTORY_CALIBRATE, value);
    if (value == CALIBRATION_END)
        return 0; /* process_signals() answers with the result */
    return test_reply(reply, FACTORY_CALIBRATE, value);
}

/* FACTORY_LED and FACTORY_RAW_AXES: a value for the factory test to act on. */
static int queue_value(uint8_t op, uint8_t length, uint8_t value, uint8_t *reply)
{
    if (!length)
        return test_error(reply, REPLY_BAD_LENGTH);
    if (op == FACTORY_LED && value > LAST_TEST_COLOR)
        return test_error(reply, REPLY_BAD_VALUE);
    factory_queue_command(op, value);
    return test_reply(reply, op, value);
}

static int change_test_model(uint8_t size, uint8_t model, uint8_t *reply)
{
    if (size != 2)
        return test_error(reply, REPLY_BAD_LENGTH);
    if (startup_stage() != STAGE_FACTORY || factory_commands.model_command || model_pending())
        return test_error(reply, REPLY_UNAVAILABLE);
    factory_commands.model_command = CMD_FACTORY;
    request_model(model);
    return 0;
}

static int drive_motors(const uint8_t *data, uint8_t size, uint8_t *reply)
{
    const MotorsRequest *motors = (const MotorsRequest *)data;
    if (size < sizeof *motors)
        return test_error(reply, REPLY_BAD_LENGTH);
    factory_queue_motors(motors->left, motors->right, motors->lt, motors->rt);
    return 0;
}

int factory_command(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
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
            return leave_factory(reply);
        case FACTORY_CALIBRATE:
            return calibrate(length, value, reply);
        case FACTORY_LED:
        case FACTORY_RAW_AXES:
            return queue_value(op, length, value, reply);
        case FACTORY_RESET:
            factory_queue_command(op, 0);
            return test_reply(reply, op, 0);
        case FACTORY_MODEL:
            return change_test_model(size, value, reply);
        case FACTORY_MOTORS:
            return drive_motors(data, size, reply);
        default:
            return test_error(reply, REPLY_UNKNOWN);
    }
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
    if (send_capacity(false) <= 0)
        return;
    send_reply(reply);
    factory_commands.model_command = 0;
}
