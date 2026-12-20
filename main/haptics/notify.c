#include "haptics/notify.h"
#include "haptics/haptics.h"
#include "haptics/grips.h"

static NotifyState notify;

void request_haptics_reload(HapticReload group)
{
    notify.group = group;
    notify.refresh = true;
}

void request_pulse(Pulse pulse)
{
    notify.request = pulse;
    notify.pending = true;
}

void notify_cancel(void)
{
    notify.shot.left = 0;
    notify.shot.right = 0;
    notify.shot.remaining_ms = 0;
    notify.long_delay_ms = 0;
    notify.short_delay_ms = 0;
    notify.train.playing = false;
    notify.locked = false;
    notify.lock_ms = 0;
    notify.silence_ms = 0;
    grips_silence();
}

void notify_play(uint8_t left, uint8_t right, uint16_t duration)
{
    notify.shot.left = left;
    notify.shot.right = right;
    notify.shot.remaining_ms = duration;
    grips_set_levels(left, right);
}

static void start_pulse(uint16_t on, uint16_t off, uint8_t left, uint8_t right, uint8_t repeat)
{
    Repeat *train = &notify.train;
    train->on_ms = on;
    train->off_ms = off;
    train->left = left;
    train->right = right;
    train->repeat = repeat;
    train->count = 0;
    train->playing = true;
    train->high = true;
    train->phase_ms = on;
    notify_play(left, right, on);
}

typedef struct {
    uint8_t left, right; /* grip levels */
    uint16_t ms;
} Burst;

/* A notification is a strong burst and a weaker one that takes over
 * SECOND_BURST_MS after the first began. Nothing else may pulse the grips
 * until the second has ended. */
typedef struct {
    Burst first, second;
} Notification;

enum { SECOND_BURST_MS = 50 };

static const Notification long_notification = {{190, 200, 400}, {75, 85, 350}};
static const Notification short_notification = {{165, 171, 200}, {65, 71, 150}};

static void play_burst(const Burst *burst)
{
    notify_play(burst->left, burst->right, burst->ms);
}

static void start_long_pulse(void)
{
    notify.locked = true;
    notify.train.playing = false;
    notify.long_delay_ms = SECOND_BURST_MS;
    notify.short_delay_ms = 0;
    play_burst(&long_notification.first);
}

static void start_short_pulse(void)
{
    notify.locked = true;
    notify.train.playing = false;
    notify.short_delay_ms = SECOND_BURST_MS;
    notify.long_delay_ms = 0;
    play_burst(&short_notification.first);
}

bool notify_locked(void)
{
    return notify.locked;
}

void notify_take_requests(void)
{
    if (notify.refresh) {
        HapticReload group = notify.group;
        notify.refresh = false;
        haptics_reload(group);
    }
    if (notify.pending) {
        Pulse pulse = notify.request;
        notify.pending = false;
        switch (pulse.type) {
            case PULSE_CUSTOM:
                if (!notify_locked())
                    start_pulse(pulse.on_ms, pulse.off_ms, pulse.left, pulse.right, pulse.repeat);
                break;
            case PULSE_CANCEL:
                notify_cancel();
                break;
            case PULSE_LONG:
                start_long_pulse();
                break;
            case PULSE_SHORT:
                start_short_pulse();
                break;
            default:
                break;
        }
    }
}

static void advance_train(void)
{
    Repeat *train = &notify.train;
    if (!train->playing)
        return;
    if (train->phase_ms)
        --train->phase_ms;
    if (train->phase_ms)
        return;

    if (train->high) {
        train->high = false;
        train->phase_ms = train->off_ms;
        /* Silence for one millisecond, which notify_tick() ends in this same
         * pass. */
        notify_play(0, 0, 1);
    } else {
        ++train->count;
        if (!train->repeat || train->count < train->repeat) {
            train->high = true;
            train->phase_ms = train->on_ms;
            notify_play(train->left, train->right, train->on_ms);
        } else {
            train->playing = false;
        }
    }
}

void notify_tick(void)
{
    advance_train();
    if (notify.long_delay_ms && !--notify.long_delay_ms)
        play_burst(&long_notification.second);
    if (notify.short_delay_ms && !--notify.short_delay_ms)
        play_burst(&short_notification.second);
    if (notify.shot.remaining_ms && !--notify.shot.remaining_ms) {
        notify.shot.left = 0;
        notify.shot.right = 0;
        notify.locked = false;
        notify.lock_ms = 0;
        grips_set_levels(0, 0);
    }
}
