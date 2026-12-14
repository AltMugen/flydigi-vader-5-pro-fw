/* The F3 command selects a continuous tone. STOP leaves the application
 * in test mode. EXIT also clears the settings and restores normal service. */
#include "test_mode.h"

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
    *power = emi.power;
    *channel = emi.channel;
}

u8 set_test_mode(u8 command, u8 power, u8 channel)
{
    switch (command) {
        case TONE_EXIT:
            stop_tone();
            emi.state = TONE_IDLE;
            emi.channel = 0;
            emi.power = 0;
            enable_test_mode(0);
            break;
        case TONE_SET:
            if (emi.state == TONE_IDLE) {
                emi.state = TONE_START;
                emi.channel = channel;
                emi.power = power;
                enable_test_mode(1);
            } else if (emi.state == TONE_RUNNING) {
                emi.state = TONE_RESTART;
                emi.channel = channel;
                emi.power = power;
            }
            break;
        case TONE_STOP:
            stop_tone();
            emi.state = TONE_IDLE;
            break;
    }
    return 1;
}
