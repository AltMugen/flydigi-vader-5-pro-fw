#include "power_modes.h"
#include "driver/delay.h"
#include "lighting/display.h"
#include "protocol/command.h"
#include "protocol/companion.h"
#include "protocol/transport.h"
#include "protocol/wake.h"
#include <string.h>

enum {
    /* A power sequence that has not finished by then restarts the controller.
     * This also ends the USB loader mode, which is the suspend sequence. */
    SEQUENCE_TIMEOUT_MS = 120000,
    /* Scheduler passes between two polls of the running sequence. */
    POLL_PASSES = 500,
    /* The link counts as idle after this long without an accepted frame. */
    LINK_IDLE_MS = 1000,
};

static uint32_t poll_ticks, started_at, accepted, last_frame;
static uint8_t idle;

static int read_wake_frames(uint8_t *version)
{
    int found = 0;
    uint8_t frame[REPORT_SIZE];
    for (uint8_t i = 0; i < 4; ++i) {
        int ok = peek_frame(frame);
        if (!ok)
            break;
        if (frame[0] == 0x5a && frame[1] == 0xa5 &&
            frame[2] == CMD_INPUT && frame[3] == INPUT_LINK_STATUS && (frame[6] || frame[7])) {
            found = ok;
            if (version)
                memcpy(version, frame + 6, 2);
        }
        poll_frame(NULL);
    }
    return found;
}

void reset_power_poll(void)
{
    poll_ticks = 0;
    started_at = ticks();
    read_wake_frames(NULL);
    TransportStats stats;
    link_stats(&stats);
    accepted = stats.accepted;
    last_frame = started_at;
    idle = 0;
}

int sequence_timed_out(void)
{
    return ticks() - started_at >= SEQUENCE_TIMEOUT_MS;
}

int poll_sequence(void)
{
    const PowerMode *mode = power_mode(sequence_mode());
    if (!mode || !mode->poll)
        return 0;
    if (++poll_ticks < POLL_PASSES)
        return 0;
    poll_ticks = 0;
    return mode->poll();
}

void enter_shutdown(void)
{
    select_output(6);
}

int shutdown_poll(void)
{
    uint8_t type, data[4], length;
    while (display_event_pending()) {
        int ok = take_display_event(&type, data, sizeof data, &length);
        if (!ok)
            break;
        if (type == 2)
            return ok;
    }
    return 0;
}

int wake_poll(void)
{
    uint8_t request[6];
    request[0] = 0x5a;
    request[1] = 0xa5;
    request[2] = 8;
    request[3] = 2;
    request[4] = 1;
    uint8_t reply[32];
    request[5] = wake_checksum(request + 2, 3);
    wake_exchange(request, sizeof request, reply, 7, 10000);
    if (reply[0] != 0x5a || reply[1] != 0xa5 || reply[2] != 8)
        return 0;
    uint8_t length = reply[3];
    uint16_t total = length + 4;
    if (!length || total > 7)
        return 0;
    if (reply[3 + length] != wake_checksum(reply + 2, length + 1))
        return 0;
    return reply[4] == 0 || reply[4] == 3;
}

int suspend_poll(void)
{
    uint8_t version[2] = {0};
    int seen = read_wake_frames(version);
    uint32_t now = ticks();
    TransportStats stats;
    link_stats(&stats);
    if (stats.accepted != accepted) {
        accepted = stats.accepted;
        last_frame = now;
        if (idle && seen)
            return seen;
    } else if (!idle && now - last_frame >= LINK_IDLE_MS) {
        idle = 1;
    }
    return 0;
}
