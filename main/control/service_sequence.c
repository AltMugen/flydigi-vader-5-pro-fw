#include "control/service_sequence.h"
#include "control/power_state.h"
#include "control/transitions.h"
#include "system/modes.h"
#include "system/stage.h"
#include "base/clock.h"
#include "base/wire.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "driver/reset.h"
#include "display/board_output.h"
#include "protocol/companion.h"
#include "protocol/transport.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum {
    /* A sequence that has not finished by then restarts the controller.
     * This also ends Main's update mode, which has nothing to poll. */
    SEQUENCE_TIMEOUT_MS = 120000,
    /* Scheduler passes between two polls of the running sequence. */
    POLL_PASSES = 500,
    /* The link counts as idle after this long without an accepted frame. */
    LINK_IDLE_MS = 1000,
    /* Frames read_wake_frames() takes from the transport in one call. */
    WAKE_FRAMES = 4,
};

/* What a sequence does: prepare and enter run once, poll is asked until it
 * says the sequence is done, and restart tells whether the controller
 * restarts then. A sequence without poll ends only by the timeout. */
typedef struct {
    void (*prepare)(void);
    void (*enter)(void);
    bool (*poll)(void);
    bool restart;
} SequenceSteps;

static void enter_shutdown(void);
static void select_off(void);
static bool shutdown_poll(void);
static bool radio_update_poll(void);
static void begin_radio_update(void);
static void begin_main_update(void);

static const SequenceSteps steps[SEQUENCE_OFF + 1] = {
    [SEQUENCE_NONE] = {0},
    [SEQUENCE_WAIT] = {0},
    [SEQUENCE_RADIO_UPDATE] = {.enter = begin_radio_update,
                               .poll = radio_update_poll,
                               .restart = true},
    [SEQUENCE_MAIN_UPDATE] = {.enter = begin_main_update},
    [SEQUENCE_OFF] = {.prepare = enter_shutdown,
                      .enter = select_off,
                      .poll = shutdown_poll,
                      .restart = true},
};

static struct {
    /* The sequence that runs, and where it is. Only set_sequence_mode()
     * changes the first, and it takes nothing past SEQUENCE_OFF. */
    ServiceSequence running;
    SequencePhase phase;
    /* Scheduler passes since the last poll. */
    uint32_t poll_passes;
    /* When the sequence began, in ticks(). */
    uint32_t started_at;
    /* The radio update: the transport's count of accepted frames when it was
     * last looked at, when that count last moved, and whether the link has
     * been idle since the sequence began. */
    uint32_t accepted, last_frame;
    bool link_idle;
} service;

/* Drops up to WAKE_FRAMES queued frames. Says whether one of them was a link
 * status with a radio version in it, and copies that version out. */
static bool read_wake_frames(uint8_t *version)
{
    bool found = false;
    uint8_t frame[REPORT_SIZE];
    for (uint8_t i = 0; i < WAKE_FRAMES; ++i) {
        if (!peek_frame(frame))
            break;
        bool link_status =
            has_sync(frame) && frame[2] == CMD_INPUT && frame[3] == INPUT_LINK_STATUS;
        const uint8_t *radio_version = frame + 6;
        if (link_status && (radio_version[0] || radio_version[1])) {
            found = true;
            if (version)
                memcpy(version, radio_version, 2);
        }
        poll_frame(NULL);
    }
    return found;
}

static void reset_power_poll(void)
{
    service.poll_passes = 0;
    service.started_at = ticks();
    read_wake_frames(NULL);
    TransportStats stats;
    transport_stats(&stats);
    service.accepted = stats.accepted;
    service.last_frame = service.started_at;
    service.link_idle = false;
}

static bool sequence_timed_out(void)
{
    return ticks() - service.started_at >= SEQUENCE_TIMEOUT_MS;
}

static bool poll_sequence(void)
{
    const SequenceSteps *sequence = &steps[service.running];
    if (!sequence->poll)
        return false;
    if (++service.poll_passes < POLL_PASSES)
        return false;
    service.poll_passes = 0;
    return sequence->poll();
}

static void enter_shutdown(void)
{
    select_output(OUTPUT_SHUTDOWN);
}

static void select_off(void)
{
    set_power_mode(RADIO_POWER_LOW_HIGH);
}

static bool shutdown_poll(void)
{
    uint8_t type, data[4], length;
    while (display_event_pending()) {
        if (!take_display_event(&type, data, sizeof data, &length))
            break;
        if (type == DISPLAY_EVENT_SHUTDOWN)
            return true;
    }
    return false;
}

static void begin_radio_update(void)
{
    set_pin_mode(PIN_STATE_SLEEP);
    route_wired();
    set_board_power(true);
    set_power_mode(RADIO_POWER_LOW_LOW);
}

static bool radio_update_poll(void)
{
    uint8_t version[2] = {0};
    bool seen = read_wake_frames(version);
    uint32_t now = ticks();
    TransportStats stats;
    transport_stats(&stats);
    if (stats.accepted != service.accepted) {
        service.accepted = stats.accepted;
        service.last_frame = now;
        if (service.link_idle && seen)
            return true;
    } else if (!service.link_idle && now - service.last_frame >= LINK_IDLE_MS) {
        service.link_idle = true;
    }
    return false;
}

static void begin_main_update(void)
{
    set_power_mode(RADIO_POWER_HIGH_HIGH);
}

static void set_sequence_mode(ServiceSequence next)
{
    if (next <= SEQUENCE_OFF)
        service.running = next;
}

void sequence_init(void)
{
    service.phase = SEQ_IDLE;
    service.running = SEQUENCE_NONE;
    reset_power_poll();
}

void sequence_begin(ServiceSequence sequence)
{
    set_sequence_mode(sequence);
    reset_power_poll();
    stop_effects();
    service.phase = SEQ_BEGIN;
}

void sequence_end(void)
{
    service.running = SEQUENCE_NONE;
    service.phase = SEQ_IDLE;
}

static void restart(void)
{
    set_startup_stage(STAGE_NORMAL);
    silence_outputs();
    stop_effects();
    board_reset();
}

void sequence_update(void)
{
    const SequenceSteps *sequence = &steps[service.running];
    switch (service.phase) {
        case SEQ_BEGIN:
            if (sequence->prepare)
                sequence->prepare();
            if (sequence->enter)
                sequence->enter();
            service.phase = SEQ_WAIT;
            break;
        case SEQ_WAIT:
            if (sequence_timed_out())
                restart();
            if (poll_sequence())
                service.phase = SEQ_COMPLETE;
            break;
        case SEQ_COMPLETE:
            if (sequence->restart)
                restart();
            set_startup_stage(STAGE_NORMAL);
            break;
        case SEQ_EXIT:
            set_startup_stage(STAGE_NORMAL);
            break;
        default:
            break;
    }
}

uint8_t sequence_outputs(void)
{
    switch (service.running) {
        case SEQUENCE_OFF:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_PROTOCOL;
        case SEQUENCE_RADIO_UPDATE:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_REPORTS;
        default:
            return SEQUENCE_RUNS;
    }
}
