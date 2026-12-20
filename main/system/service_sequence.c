#include "system/service_sequence.h"
#include "system/modes.h"
#include "system/power_state.h"
#include "system/stage.h"
#include "system/transitions.h"
#include "base/clock.h"
#include "base/util.h"
#include "base/wire.h"
#include "driver/optional_peripheral.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "driver/reset.h"
#include "display/board_output.h"
#include "protocol/companion.h"
#include "protocol/transport.h"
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
    /* Passes the wake sequence waits before it starts. Kept from the factory
     * image, unused: nothing starts SEQUENCE_WAKE. */
    WAKE_DELAY_PASSES = 30,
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
static void select_wake(void);
static bool wake_poll(void);

static const SequenceSteps steps[SEQUENCE_OFF + 1] = {
    [SEQUENCE_NONE] = {0},
    [SEQUENCE_WAIT] = {0},
    [SEQUENCE_RADIO_UPDATE] = {.enter = begin_radio_update,
                               .poll = radio_update_poll,
                               .restart = true},
    [SEQUENCE_MAIN_UPDATE] = {.enter = begin_main_update},
    /* Kept from the factory image, unused: nothing starts SEQUENCE_WAKE. */
    [SEQUENCE_WAKE] = {.enter = select_wake, .poll = wake_poll, .restart = true},
    [SEQUENCE_OFF] = {.prepare = enter_shutdown,
                      .enter = select_off,
                      .poll = shutdown_poll,
                      .restart = true},
};

static const ServiceSequence services[] = {
    [SERVICE_MAIN_UPDATE] = SEQUENCE_MAIN_UPDATE,
    [SERVICE_RADIO_UPDATE] = SEQUENCE_RADIO_UPDATE,
    [SERVICE_POWER_OFF] = SEQUENCE_OFF,
    [SERVICE_WAIT] = SEQUENCE_WAIT,
};

static struct {
    /* The sequence that runs, and where it is. Only set_sequence_mode()
     * changes the first, and it takes nothing past SEQUENCE_OFF. */
    ServiceSequence running;
    SequencePhase phase;
    /* SEQUENCE_WAKE alone: its first pass is over, and the passes waited
     * since. Kept from the factory image, unused. */
    bool notified;
    uint8_t wake_delay;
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

/* Kept from the factory image, unused: nothing starts SEQUENCE_WAKE. */
static void select_wake(void)
{
    set_power_mode(RADIO_POWER_HIGH_HIGH);
}

/* Kept from the factory image, unused: nothing starts SEQUENCE_WAKE. Asks the
 * part of driver/optional_peripheral.c for its state; the stub there leaves no
 * reply. */
static bool wake_poll(void)
{
    uint8_t request[6];
    start_frame(request, 8);
    request[3] = 2;
    request[4] = 1;
    uint8_t reply[32];
    request[5] = wake_checksum(request + 2, 3);
    wake_exchange(request, sizeof request, reply, 7, 10000);
    if (!has_sync(reply) || reply[2] != 8)
        return false;
    uint8_t length = reply[3];
    uint16_t total = length + 4;
    if (!length || total > 7)
        return false;
    if (reply[3 + length] != wake_checksum(reply + 2, length + 1))
        return false;
    return reply[4] == 0 || reply[4] == 3;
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
    service.notified = false;
    service.wake_delay = 0;
}

void sequence_begin(ServiceSequence sequence)
{
    set_sequence_mode(sequence);
    reset_power_poll();
    service.notified = false;
    service.wake_delay = 0;
    stop_effects();
    service.phase = SEQ_BEGIN;
}

void sequence_end(void)
{
    service.running = SEQUENCE_NONE;
    service.notified = false;
    service.wake_delay = 0;
    service.phase = SEQ_IDLE;
}

static void restart(void)
{
    set_startup_stage(STAGE_NORMAL);
    silence_outputs();
    stop_effects();
    board_reset();
}

/* The wake sequence lets one pass go by and then WAKE_DELAY_PASSES more
 * before it begins. Says whether it is still waiting. */
static bool wake_delayed(void)
{
    if (!service.notified) {
        service.notified = true;
        service.wake_delay = 0;
        return true;
    }
    if (service.wake_delay < WAKE_DELAY_PASSES) {
        ++service.wake_delay;
        return true;
    }
    return false;
}

void sequence_update(void)
{
    const SequenceSteps *sequence = &steps[service.running];
    switch (service.phase) {
        case SEQ_BEGIN:
            if (service.running == SEQUENCE_WAKE && wake_delayed())
                break;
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

bool request_service(ServiceRequest request)
{
    if (request >= ARRAY_SIZE(services))
        return false;
    start_power_sequence(STAGE_SEQUENCE, services[request]);
    return true;
}

uint8_t sequence_outputs(void)
{
    switch (service.running) {
        case SEQUENCE_WAKE:
            return service.phase == SEQ_BEGIN ? SEQUENCE_RUNS : 0;
        case SEQUENCE_OFF:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_PROTOCOL;
        case SEQUENCE_RADIO_UPDATE:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_REPORTS;
        default:
            return SEQUENCE_RUNS;
    }
}
