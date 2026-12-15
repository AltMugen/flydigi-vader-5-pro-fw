#ifndef F5_TEST_MODE_H
#define F5_TEST_MODE_H

#include "timer.h"
#include "emi.h"
#include "app.h"
#ifdef F5_DONGLE
#include "receiver.h"
#endif

typedef enum { TONE_IDLE, TONE_START, TONE_RUNNING, TONE_RESTART } ToneState;

typedef struct {
    ToneState state;
    u8 channel, power;
    u8 reserved;
} ToneTest;
STATIC_ASSERT(tone_layout, sizeof(ToneTest) == 4 && offsetof(ToneTest, channel) == 1);

extern ToneTest tone_test;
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

static inline int can_set_mode(u8 command)
{
    if (command == TONE_EXIT || command == TONE_SET || command == TONE_STOP)
        return 1;
    return 0;
}

/* A valid query returns the current settings without scheduling a tone. */
static inline void reply_test_mode(const ModeRequest *request)
{
    ModeReply reply = {0};
    u8 power = 0, channel = 0;
    u8 accepted = 0;
    const int command = request->operation;
    if (command >= TONE_EXIT && command <= TONE_QUERY && request->power < 64) {
        accepted = 1;
        if (can_set_mode(command))
            accepted = set_test_mode(command, request->power, request->channel);
    }

    read_mode(&power, &channel);
    reply.sync[0] = SYNC_FIRST;
    reply.sync[1] = SYNC_SECOND;
    reply.command = CMD_MODE;
    reply.length = 6;
    reply.accepted = accepted;
    reply.enabled = test_mode_active();
    reply.power = power;
    reply.channel = channel;
    const u8 *data = (const u8 *)&reply;
    reply.checksum = byte_sum(data + offsetof(ModeReply, command), reply.length);
    send_controller(data, sizeof reply);
}

#endif
