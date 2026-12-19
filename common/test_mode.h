#ifndef F5_TEST_MODE_H
#define F5_TEST_MODE_H

#include "timer.h"
#include "emi.h"
#include "protocol.h"
#ifdef F5_DONGLE
#include "receiver.h"
#else
#include "settings.h"
#endif

typedef enum { TONE_IDLE, TONE_START, TONE_RUNNING, TONE_RESTART } ToneState;

typedef struct {
    ToneState state;
    u8 channel, power;
    u8 reserved;
} ToneTest;
STATIC_ASSERT(tone_layout, sizeof(ToneTest) == 4 && offsetof(ToneTest, channel) == 1);

extern ToneTest tone_test;
void single_tone(u8 level, signed char channel);
void read_mode(u8 *power, u8 *channel);
u8 set_test_mode(u8 command, u8 power, u8 channel);

/* Both images leave the fourth byte of the tone state untouched. */
static inline void reset_tone(void)
{
    tone_test.state = TONE_IDLE;
    tone_test.channel = 0;
    tone_test.power = 0;
}

static inline int test_mode_active(void)
{
#ifdef F5_CONTROLLER
    return app_config.mode == MODE_EMI;
#else
    return receiver_config.test_enabled == 1;
#endif
}

static inline void stop_tone(void)
{
    rf_emi_stop();
    sleep_us(50 * 1000);
}

static inline void start_tone(void)
{
    single_tone(tone_test.power, tone_test.channel);
    tone_test.state = TONE_RUNNING;
}

static inline void process_tone(void)
{
    switch (tone_test.state) {
        case TONE_IDLE:
        case TONE_RUNNING:
            break;
        case TONE_START:
            start_tone();
            break;
        case TONE_RESTART:
            stop_tone();
            start_tone();
            break;
    }
}

/* Answer an F3 request from the host with the resulting tone settings. */
void reply_test_mode(const ModeRequest *request);

#endif
