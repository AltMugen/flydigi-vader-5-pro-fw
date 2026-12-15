/* The F3 command selects a continuous tone. STOP leaves the application
 * in test mode. EXIT also clears the settings and restores normal service. */
#include "test_mode.h"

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
    }
    return 1;
}
