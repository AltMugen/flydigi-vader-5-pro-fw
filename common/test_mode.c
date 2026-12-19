/* The F3 command selects a continuous tone. STOP leaves the application
 * in test mode. EXIT also clears the settings and restores normal service. */
#include "test_mode.h"
#include "usb_device.h"

ToneTest tone_test = {.state = TONE_IDLE};

static void enable_test_mode(int enabled)
{
#ifdef F5_CONTROLLER
    app_config.mode = enabled ? MODE_EMI : MODE_USB;
#else
    receiver_config.test_enabled = enabled;
#endif
}

void read_mode(u8 *power, u8 *channel)
{
    *power = tone_test.power;
    *channel = tone_test.channel;
}

u8 set_test_mode(u8 command, u8 power, u8 channel)
{
    switch (command) {
        case TONE_EXIT:
            stop_tone();
            reset_tone();
            enable_test_mode(0);
            break;
        case TONE_SET:
            if (tone_test.state == TONE_IDLE) {
                tone_test.state = TONE_START;
                tone_test.channel = channel;
                tone_test.power = power;
                enable_test_mode(1);
            } else if (tone_test.state == TONE_RUNNING) {
                tone_test.state = TONE_RESTART;
                tone_test.channel = channel;
                tone_test.power = power;
            }
            break;
        case TONE_STOP:
            stop_tone();
            tone_test.state = TONE_IDLE;
            break;
        default:
            break;
    }
    return 1;
}

static int can_set_mode(u8 command)
{
    return command == TONE_EXIT || command == TONE_SET || command == TONE_STOP;
}

/* A valid query returns the current settings without scheduling a tone. */
void reply_test_mode(const ModeRequest *request)
{
    ModeReply reply = {.sync = {SYNC_FIRST, SYNC_SECOND}, .command = CMD_MODE, .length = 6};
    u8 power = 0, channel = 0;
    u8 accepted = 0;
    const int command = request->operation;
    if (command >= TONE_EXIT && command <= TONE_QUERY && request->power < 64) {
        accepted = 1;
        if (can_set_mode(command))
            accepted = set_test_mode(command, request->power, request->channel);
    }

    read_mode(&power, &channel);
    reply.accepted = accepted;
    reply.enabled = test_mode_active();
    reply.power = power;
    reply.channel = channel;
    const u8 *data = (const u8 *)&reply;
    reply.checksum = byte_sum(data + offsetof(ModeReply, command), reply.length);
    send_controller(data, sizeof reply);
}
