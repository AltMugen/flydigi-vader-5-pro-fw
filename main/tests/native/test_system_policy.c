/* Which state the scheduler runs, and when the controller sleeps or leaves
 * standby. Built for and run on the build machine. */
#include "control/sleep_policy.h"
#include "control/state_select.h"
#include <assert.h>
#include <stdio.h>

enum {
    /* One value past the end of each enumeration is tried as well. */
    STAGES = STAGE_FACTORY + 2,
    POWERS = DEVICE_RESUMING + 2,
    MODES = CONNECTION_LAST + 2,
    TRANSPORTS = TRANSPORT_INJECTED + 2,
    LINKS = LINK_LAST + 1,
    NOT_SEEN = 0xff, /* link_changed() before the first link status */
    HOLD_MS = 6000,
    LOST_TICKS = 500,
};

/* A controller that is on, in the normal stage. */
static const RunState running[][2] = {
    [CONNECTION_DONGLE] = {[TRANSPORT_CABLE] = STATE_RUN,
                           [TRANSPORT_WIRELESS] = STATE_RUN_WIRELESS},
    [CONNECTION_BLUETOOTH] = {[TRANSPORT_CABLE] = STATE_RUN,
                              [TRANSPORT_WIRELESS] = STATE_COMPANION},
    [CONNECTION_DONGLE_ALIAS] = {[TRANSPORT_CABLE] = STATE_RUN,
                                 [TRANSPORT_WIRELESS] = STATE_RUN_WIRELESS},
    [CONNECTION_BLUETOOTH_ALIAS] = {[TRANSPORT_CABLE] = STATE_RUN,
                                    [TRANSPORT_WIRELESS] = STATE_COMPANION},
    [CONNECTION_SWITCH] = {STATE_COMPANION, STATE_COMPANION},
    [CONNECTION_FLASHPLAY] = {STATE_RAW, STATE_RAW},
};

/* What the state is in a mode that exists, by stage and then by power. */
static RunState expected_state(unsigned stage, unsigned power, unsigned mode, unsigned transport)
{
    static const RunState standby[] = {
        [STAGE_NORMAL] = STATE_SLEEP,
        [STAGE_SEQUENCE] = STATE_SEQUENCE,
        [STAGE_FACTORY] = STATE_FACTORY,
    };
    if (power == DEVICE_STANDBY)
        return standby[stage];
    if (transport == TRANSPORT_INJECTED)
        return STATE_BOOT;
    if (stage != STAGE_NORMAL)
        return standby[stage];
    return power == DEVICE_RESUMING ? STATE_READY : running[mode][transport];
}

static void check_state_table(void)
{
    for (unsigned stage = 0; stage < STAGES; ++stage)
        for (unsigned power = 0; power < POWERS; ++power)
            for (unsigned mode = 0; mode < MODES; ++mode)
                for (unsigned transport = 0; transport < TRANSPORTS; ++transport) {
                    bool known = stage <= STAGE_FACTORY && power <= DEVICE_RESUMING &&
                                 mode >= CONNECTION_DONGLE && mode <= CONNECTION_LAST &&
                                 transport <= TRANSPORT_INJECTED;
                    RunState expected =
                        known ? expected_state(stage, power, mode, transport) : STATE_BOOT;
                    assert(select_state(stage, power, mode, transport) == expected);
                }

    /* A byte far outside its enumeration is refused like the one just past it. */
    assert(select_state(0xff, DEVICE_STANDBY, CONNECTION_DONGLE, TRANSPORT_CABLE) == STATE_BOOT);
    assert(select_state(STAGE_FACTORY, 0xff, CONNECTION_DONGLE, TRANSPORT_CABLE) == STATE_BOOT);
    assert(select_state(STAGE_FACTORY, DEVICE_ON, 0xff, TRANSPORT_CABLE) == STATE_BOOT);
    assert(select_state(STAGE_FACTORY, DEVICE_ON, CONNECTION_DONGLE, 0xff) == STATE_BOOT);
}

static void check_resume(void)
{
    static const bool is_running[STATE_COUNT + 1] = {
        [STATE_RUN] = true,
        [STATE_RUN_WIRELESS] = true,
        [STATE_COMPANION] = true,
        [STATE_RAW] = true,
    };
    for (unsigned from = 0; from <= STATE_COUNT; ++from)
        for (unsigned to = 0; to <= STATE_COUNT; ++to) {
            bool expected =
                is_running[to] && from != to && (is_running[from] || from == STATE_SLEEP);
            assert(can_resume(from, to) == expected);
        }
}

/* Every combination of four flags, one of them in each bit. */
#define FLAG(flags, bit) (((flags) >> (bit)) & 1)

static void check_standby(void)
{
    for (unsigned flags = 0; flags < 16; ++flags) {
        bool cable = FLAG(flags, 0), charging = FLAG(flags, 1);
        bool home = FLAG(flags, 2), standby = FLAG(flags, 3);
        /* Only standby is left this way. Home comes before a pulled cable. */
        StandbyExit expected = cable || charging ? STANDBY_STAY : STANDBY_SLEEP;
        if (home)
            expected = STANDBY_RESTART;
        if (!standby)
            expected = STANDBY_STAY;
        assert(wake_action(standby, cable, charging, home) == expected);
    }

    /* Taken off the last source of power, having been on the cable before. */
    for (unsigned flags = 0; flags < 8; ++flags)
        assert(just_unplugged(FLAG(flags, 2), FLAG(flags, 1), FLAG(flags, 0)) == (flags == 4));

    /* In a dock that holds it, or switched off and charging. */
    for (unsigned flags = 0; flags < 16; ++flags) {
        bool cable = FLAG(flags, 0), connected = FLAG(flags, 1);
        bool active = FLAG(flags, 2), charging = FLAG(flags, 3);
        bool docked = (flags & 3) == 3, only_charging = (flags & 12) == 8;
        assert(low_power_needed(cable, connected, active, charging) == (docked || only_charging));
    }
}

static void check_saved_state(void)
{
    assert(saved_state(SLEEP_IDLE) == SAVED_IDLE);
    assert(saved_state(SLEEP_USER) == SAVED_WAKE);
    assert(saved_state(SLEEP_BATTERY) == SAVED_IDLE);
    assert(saved_state(SLEEP_LINK) == SAVED_IDLE);
    assert(saved_state(SLEEP_UNPLUGGED) == SAVED_UNPLUGGED);

    /* A sleep the user asked for needs no standby on the charger. */
    for (int charging = 0; charging < 2; ++charging) {
        assert(standby_needed(SAVED_IDLE, charging));
        assert(standby_needed(SAVED_UNPLUGGED, charging));
        assert(standby_needed(SAVED_WAKE, charging) == !charging);
        assert(!standby_needed(SAVED_NOTHING, charging));
        assert(!standby_needed(SAVED_RESUME, charging));
        assert(!standby_needed(SAVED_QUICK, charging));
    }
}

static void check_idle_time(void)
{
    for (unsigned minutes = 0; minutes < 256; ++minutes)
        assert(idle_seconds(minutes, false) == 60);
    assert(idle_seconds(0, true) == 15 * 60);
    for (unsigned minutes = 1; minutes < 255; ++minutes)
        assert(idle_seconds(minutes, true) == 60 * minutes);
    assert(idle_seconds(255, true) == 0);
}

static void check_hold(void)
{
    /* The second and third start cross the wrap of the millisecond count. */
    static const uint32_t starts[] = {0, UINT32_MAX - HOLD_MS + 1, UINT32_MAX - 10, 123456};
    HoldTimer timer;
    for (unsigned i = 0; i < sizeof starts / sizeof *starts; ++i) {
        uint32_t start = starts[i];
        hold_init(&timer);

        /* Nothing is reported until the button has been pressed. */
        assert(hold_poll(&timer, true, start) == HOLD_IDLE);
        assert(hold_poll(&timer, false, start + HOLD_MS) == HOLD_IDLE);

        /* A second press does not move the deadline, which is reported once. */
        assert(hold_start(&timer, start) == HOLD_STARTED);
        assert(hold_start(&timer, start + 1000) == HOLD_IDLE);
        assert(hold_poll(&timer, true, start) == HOLD_IDLE);
        assert(hold_poll(&timer, true, start + HOLD_MS - 1) == HOLD_IDLE);
        assert(hold_poll(&timer, true, start + HOLD_MS) == HOLD_DONE);
        assert(hold_poll(&timer, true, start + HOLD_MS + 1) == HOLD_IDLE);

        /* A poll that comes late still ends it. */
        assert(hold_start(&timer, start) == HOLD_STARTED);
        assert(hold_poll(&timer, true, start + 2 * HOLD_MS) == HOLD_DONE);

        /* Letting go ends it at once. */
        assert(hold_start(&timer, start) == HOLD_STARTED);
        assert(hold_poll(&timer, false, start) == HOLD_DONE);
        assert(hold_poll(&timer, false, start + HOLD_MS) == HOLD_IDLE);

        /* Starting over forgets a press. */
        assert(hold_start(&timer, start) == HOLD_STARTED);
        hold_init(&timer);
        assert(hold_poll(&timer, false, start + HOLD_MS) == HOLD_IDLE);
    }
}

/* The tick that ends the countdown, 0 when none of them does. */
static unsigned ticks_to_sleep(DisconnectTimer *timer)
{
    unsigned ended = 0;
    for (unsigned tick = 1; tick <= 2 * LOST_TICKS; ++tick)
        if (disconnect_tick(timer)) {
            assert(!ended);
            ended = tick;
        }
    return ended;
}

static void check_disconnect(void)
{
    static const uint8_t transports[] = {TRANSPORT_CABLE, TRANSPORT_WIRELESS, TRANSPORT_INJECTED,
                                         NOT_SEEN};
    static const uint8_t links[] = {LINK_SEARCHING, LINK_CONNECTED, LINK_UNPAIRED, LINK_LAST,
                                    NOT_SEEN};
    DisconnectTimer timer;
    /* Only a link that was up and goes to LINK_SEARCHING or LINK_LAST starts
     * the countdown, in the NS position or in Bluetooth off the cable;
     * LINK_UNPAIRED does not. */
    for (unsigned mode = 0; mode < MODES; ++mode)
        for (unsigned t = 0; t < sizeof transports; ++t)
            for (unsigned before = 0; before < sizeof links; ++before)
                for (unsigned after = 0; after < LINKS; ++after) {
                    bool watched =
                        mode == CONNECTION_SWITCH ||
                        (mode == CONNECTION_BLUETOOTH && transports[t] == TRANSPORT_WIRELESS);
                    bool lost = links[before] == LINK_CONNECTED &&
                                (after == LINK_SEARCHING || after == LINK_LAST);
                    disconnect_init(&timer);
                    disconnect_update(&timer, mode, transports[t], links[before], after);
                    assert(ticks_to_sleep(&timer) == (watched && lost ? LOST_TICKS : 0));
                }

    /* Another report without a loss lets the countdown run on; another loss
     * starts it over. */
    disconnect_init(&timer);
    disconnect_update(&timer, CONNECTION_SWITCH, TRANSPORT_WIRELESS, LINK_CONNECTED,
                      LINK_SEARCHING);
    for (unsigned tick = 0; tick < 100; ++tick)
        assert(!disconnect_tick(&timer));
    DisconnectTimer again = timer;
    disconnect_update(&timer, CONNECTION_SWITCH, TRANSPORT_WIRELESS, LINK_SEARCHING,
                      LINK_SEARCHING);
    assert(ticks_to_sleep(&timer) == LOST_TICKS - 100);
    disconnect_update(&again, CONNECTION_SWITCH, TRANSPORT_WIRELESS, LINK_CONNECTED,
                      LINK_SEARCHING);
    assert(ticks_to_sleep(&again) == LOST_TICKS);

    disconnect_update(&timer, CONNECTION_SWITCH, TRANSPORT_WIRELESS, LINK_CONNECTED,
                      LINK_SEARCHING);
    disconnect_cancel(&timer);
    assert(ticks_to_sleep(&timer) == 0);

    /* A link that is back ends the countdown, over the radio or the cable;
     * LINK_UNPAIRED lets it run on. */
    static const uint8_t back[] = {TRANSPORT_WIRELESS, TRANSPORT_CABLE};
    for (unsigned t = 0; t < sizeof back; ++t) {
        disconnect_update(&timer, CONNECTION_BLUETOOTH, TRANSPORT_WIRELESS, LINK_CONNECTED,
                          LINK_SEARCHING);
        assert(!disconnect_tick(&timer));
        disconnect_update(&timer, CONNECTION_BLUETOOTH, back[t], LINK_SEARCHING, LINK_CONNECTED);
        assert(ticks_to_sleep(&timer) == 0);
    }
    disconnect_update(&timer, CONNECTION_BLUETOOTH, TRANSPORT_WIRELESS, LINK_CONNECTED,
                      LINK_SEARCHING);
    disconnect_update(&timer, CONNECTION_BLUETOOTH, TRANSPORT_WIRELESS, LINK_SEARCHING,
                      LINK_UNPAIRED);
    assert(ticks_to_sleep(&timer) == LOST_TICKS);
}

int main(void)
{
    check_state_table();
    check_resume();
    puts("State selection, values outside their enumerations and resuming passed");
    check_standby();
    check_saved_state();
    puts("Leaving standby, low power and the saved sleep state passed");
    check_idle_time();
    check_hold();
    check_disconnect();
    puts("Idle time, the held sleep button and the lost link countdown passed");
    return 0;
}
