#include "display/board_pairing.h"
#include "display/board_output.h"
#include "display/display.h"
#include "display/link.h"
#include "driver/delay.h"
#include "protocol/board.h"
#include "system/change_queue.h"
#include "system/modes.h"
#include "system/pairing.h"

/* The pairing byte of a board report: who reports in the high nibble, a
 * PairState in the low one. */
typedef enum {
    PAIR_KIND_CABLE = 1,   /* applied as TRANSPORT_CABLE */
    PAIR_KIND_WIRELESS = 3 /* applied as TRANSPORT_WIRELESS */
} PairKind;

/* request_pairing() takes the value as the new LinkStatus. What 3 means is
 * not known; it is accepted like the others. */
typedef enum {
    PAIR_STATE_SEARCHING,
    PAIR_STATE_LINKED,
    PAIR_STATE_RESET, /* the board dropped its peer, so the stored pairing goes too */
    PAIR_STATE_LAST = 3
} PairState;

enum {
    PAIRING_QUIET_MS = 900, /* no version request this soon after a pairing request */
    PAIRING_TIMEOUT_MS = 3000
};

static BoardPairing pairing;

void handle_pairing_code(uint8_t code)
{
    uint8_t kind = code >> 4, state = code & 15;
    if (state > PAIR_STATE_LAST || (kind != PAIR_KIND_CABLE && kind != PAIR_KIND_WIRELESS))
        return;
    if (pairing.seen && pairing.last == code) {
        if (pairing.repeats < 255)
            ++pairing.repeats;
        return;
    }
    pairing.seen = true;
    pairing.last = code;
    if (pairing.changes < 255)
        ++pairing.changes;
    if (!pairing.allowed)
        return;
    if (state == PAIR_STATE_RESET)
        reset_current_pairing();
    else if (state == PAIR_STATE_LINKED && kind != PAIR_KIND_CABLE)
        mark_paired();
    request_pairing(kind == PAIR_KIND_CABLE ? TRANSPORT_CABLE : TRANSPORT_WIRELESS, state);
}

uint8_t pairing_code(void)
{
    return pairing.last;
}

bool pairing_enabled(void)
{
    return pairing.allowed;
}

uint8_t pairing_changes(void)
{
    return pairing.changes;
}

uint8_t pairing_repeats(void)
{
    return pairing.repeats;
}

void request_pairing_display(void)
{
    if (!pairing.requested && !pairing.waiting)
        pairing.requested = true;
}

void board_pairing_begin(bool allowed)
{
    pairing.allowed = allowed;
    pairing.seen = false;
}

void board_pairing_stop(void)
{
    pairing.requested = false;
    pairing.waiting = false;
    pairing.allowed = false;
    pairing.seen = false;
}

void board_pairing_wait(void)
{
    uint32_t now = ticks();
    pairing.waiting = true;
    pairing.start = now;
    pairing.last_probe = now;
}

/* True when the wait is over: the board answered or the time ran out. */
static bool tick_pairing(void)
{
    uint32_t now = ticks();
    uint32_t elapsed = now - pairing.start;
    uint8_t version[2];
    if (elapsed >= PAIRING_TIMEOUT_MS)
        return true;
    if (elapsed >= PAIRING_QUIET_MS && now - pairing.last_probe >= PROBE_INTERVAL_MS) {
        pairing.last_probe = now;
        return link_probe(version) != 0;
    }
    return false;
}

bool board_pairing_service(void)
{
    if (pairing.requested) {
        pairing.requested = false;
        display_invalidate();
        board_pair(BOARD_PAIR);
        board_pairing_wait();
        return true;
    }
    if (pairing.waiting) {
        if (tick_pairing())
            pairing.waiting = false;
        return true;
    }
    return false;
}
