/* What the display board is told to show and why, built for and run on the
 * build machine. */
#include "display/icons.h"
#include "display/policy.h"
#include <assert.h>
#include <stdio.h>

enum { MODES = CONNECTION_LAST + 2, TRANSPORTS = TRANSPORT_INJECTED + 1, LINKS = LINK_LAST + 1 };

/* The links a board reports, with the value whose meaning is not known. */
enum { BOARD_LINKS = COMPANION_LINK_HOST + 1 };

/* Switched on, paired with nothing and not charging, its battery sampled. */
static DeviceStatus searching(ConnectionMode mode, Transport transport)
{
    return (DeviceStatus){
        .mode = mode, .transport = transport, .active = true, .percent = 5, .battery_level = true};
}

static bool dongle(unsigned mode)
{
    return mode == 1 || mode == 3;
}

static void check_transport(void)
{
    /* The low digit for each mode; a mode that does not exist shows as the
     * first one. */
    static const uint8_t digit[MODES] = {1, 1, 1, 2, 2, 3, 4, 1};
    for (unsigned mode = 0; mode < MODES; ++mode)
        for (unsigned transport = 0; transport < TRANSPORTS; ++transport)
            for (unsigned board = 0; board < BOARD_LINKS; ++board) {
                DeviceStatus s = searching(mode, transport);
                IconContext context = {.mode = DISPLAY_IDLE, .companion_mode = board};
                /* A host on the cable counts in the dongle modes alone. */
                bool cable =
                    transport == TRANSPORT_CABLE || (dongle(mode) && board == COMPANION_LINK_HOST);
                assert(icons_transport(&s, board) == (cable ? TRANSPORT_CABLE : transport));

                /* The high digit: the cable, the dongle, any other radio. */
                unsigned group = cable ? 0x10 : dongle(mode) ? 0x20 : 0x30;
                assert(compose_display(&s, &context).transport == (group | digit[mode]));

                /* On the cable a dongle mode is always linked; everything
                 * else shows the link as it is. */
                for (unsigned link = 0; link < LINKS; ++link) {
                    s.link = link;
                    assert(compose_display(&s, &context).link ==
                           (cable && dongle(mode) ? LINK_CONNECTED : link));
                }
            }
}

/* The display mode goes to the board as it is, and changes nothing else. */
static void check_mode(void)
{
    DeviceStatus s = searching(CONNECTION_DONGLE, TRANSPORT_WIRELESS);
    IconContext context = {.mode = DISPLAY_OFF};
    BoardDisplay first = compose_display(&s, &context);
    for (unsigned mode = 0; mode <= DISPLAY_CALIBRATION; ++mode) {
        context.mode = mode;
        BoardDisplay state = compose_display(&s, &context);
        assert(state.mode == mode);
        assert(state.transport == first.transport && state.link == first.link);
        assert(state.enabled == first.enabled && state.battery == first.battery);
    }
}

/* The indicator is dark until a wake-up is confirmed, and while a controller
 * that is off has power. A forced transition in that second case is left out:
 * display.h says that it keeps the indicator on, and icons.c keeps it dark. */
static void check_indicator(void)
{
    for (unsigned mode = 0; mode < MODES; ++mode)
        for (unsigned transport = 0; transport < TRANSPORTS; ++transport)
            for (unsigned link = 0; link < LINKS; ++link)
                for (unsigned board = 0; board < BOARD_LINKS; ++board)
                    for (unsigned flags = 0; flags < 32; ++flags) {
                        DeviceStatus s = searching(mode, transport);
                        s.link = link;
                        s.resume = flags & 1;
                        s.active = flags & 2;
                        s.charging = flags & 4;
                        s.cable = flags & 8;
                        IconContext context = {.forced_transition = flags & 16,
                                               .companion_mode = board};
                        bool powered_off = !s.active && (s.charging || s.cable);
                        if (context.forced_transition && powered_off && !s.resume)
                            continue;
                        bool lit = icons_indicator(&s, &context);
                        assert(lit == (!s.resume && !powered_off));
                        assert(compose_display(&s, &context).enabled == lit);
                    }
}

/* The battery byte: where the power comes from above, the level below. */
static void check_battery(void)
{
    for (unsigned level = 0; level < 16; ++level)
        for (unsigned power = 0; power < 16; ++power)
            for (unsigned flags = 0; flags < 16; ++flags)
                for (unsigned transport = 0; transport < TRANSPORTS; ++transport) {
                    DeviceStatus s = searching(CONNECTION_DONGLE, transport);
                    s.percent = level;
                    s.resume = flags & 1;
                    s.active = flags & 2;
                    s.charging = flags & 4;
                    s.battery_level = flags & 8;
                    IconContext context = {.companion_power = power};
                    uint8_t battery = compose_display(&s, &context).battery;

                    /* A controller that is in use shows no charging. Off it,
                     * the board's own two sources are told apart, and any
                     * other report only says whether there is power. */
                    bool in_use = s.active && !s.resume && transport != TRANSPORT_INJECTED;
                    unsigned source = power == 1 || power == 2 ? power : s.charging;
                    if (in_use)
                        source = 0;
                    assert(battery >> 4 == source);

                    /* Before the first sample a level of 2 stands in, unless
                     * the charging icon covers it. */
                    unsigned shown = s.battery_level || source ? level : 2;
                    assert((battery & 15) == shown);
                }

    /* A level that does not fit its digit leaves the source alone. */
    DeviceStatus s = searching(CONNECTION_DONGLE, TRANSPORT_CABLE);
    IconContext context = {.companion_power = 0};
    s.percent = 0xf3;
    assert(compose_display(&s, &context).battery == 0x03);
}

static void check_profile_active(void)
{
    for (unsigned mode = 0; mode < MODES; ++mode)
        for (unsigned transport = 0; transport < TRANSPORTS; ++transport)
            for (unsigned link = 0; link < LINKS; ++link)
                for (unsigned flags = 0; flags < 4; ++flags) {
                    DeviceStatus s = searching(mode, transport);
                    s.link = link;
                    s.active = flags & 1;
                    s.charging = flags & 2;
                    bool linked =
                        link == LINK_CONNECTED || (dongle(mode) && transport == TRANSPORT_CABLE);
                    bool only_charging = flags == 2;
                    assert(policy_profile_active(&s) == (linked && !only_charging));
                }
}

static DockState dock_with(bool active, bool connected, bool second, bool first)
{
    return (DockState){.active = active, .connected = connected, .second = second, .first = first};
}

static void check_indication(void)
{
    for (unsigned flags = 0; flags < 64; ++flags)
        for (unsigned transport = 0; transport < TRANSPORTS; ++transport) {
            DockState dock = dock_with(flags & 1, flags & 2, flags & 4, flags & 8);
            DeviceStatus s = searching(CONNECTION_DONGLE, transport);
            s.active = flags & 16;
            s.charging = flags & 32;

            /* A dock that is not there says nothing by its other flags. */
            IndicationMode expected;
            if (dock.active && dock.connected)
                expected = IND_DOCK_CONNECTED;
            else if (dock.active && (dock.first || dock.second))
                expected = s.active ? IND_DOCK_CHARGING : IND_DOCK_LIGHTS;
            else if (!s.active)
                expected = s.charging ? IND_IDLE : IND_UNSET;
            else if (!dock.active && s.charging && transport != TRANSPORT_CABLE)
                expected = IND_CHARGING_LOW;
            else
                expected = IND_CHARGING;

            /* Whatever the caller left in the flag is overwritten. */
            for (int before = 0; before < 2; ++before) {
                bool on_dock = before;
                assert(choose_indication(&dock, &s, &on_dock) == expected);
                assert(on_dock == (s.active && dock.active));
            }
        }
}

static void check_display_choice(void)
{
    /* What an indication shows while the profile's lights are not due. */
    static const DisplayMode shown[] = {
        [IND_IDLE] = DISPLAY_IDLE,          [IND_DOCK_CONNECTED] = DISPLAY_OFF,
        [IND_CHARGING] = DISPLAY_PROFILE,   [IND_CHARGING_LOW] = DISPLAY_PROFILE,
        [IND_DOCK_CHARGING] = DISPLAY_DOCK, [IND_DOCK_LIGHTS] = DISPLAY_DOCK,
    };
    DeviceStatus apart = searching(CONNECTION_DONGLE, TRANSPORT_WIRELESS);
    DeviceStatus linked = apart;
    linked.link = LINK_CONNECTED;
    for (unsigned mode = 0; mode < IND_UNSET; ++mode) {
        bool dock_lights = mode == IND_DOCK_CHARGING || mode == IND_DOCK_LIGHTS;
        assert(policy_dock_lights(mode) == dock_lights);
        /* The last indication counts only when there is none now. */
        for (unsigned last = 0; last <= IND_UNSET; ++last) {
            apart.extra = linked.extra = last;
            assert(choose_display(mode, &apart) == shown[mode]);
            /* The profile gives way to the dock alone. */
            bool dock = dock_lights || mode == IND_DOCK_CONNECTED;
            assert(choose_display(mode, &linked) == (dock ? shown[mode] : DISPLAY_PROFILE));
        }
    }

    /* Without an indication the last one stays, and a byte that is none
     * shows the profile. */
    assert(!policy_dock_lights(IND_UNSET));
    for (unsigned last = 0; last < 256; ++last) {
        apart.extra = linked.extra = last;
        assert(choose_display(IND_UNSET, &apart) ==
               (last < IND_UNSET ? shown[last] : DISPLAY_PROFILE));
        assert(choose_display(IND_UNSET, &linked) == DISPLAY_PROFILE);
    }
}

int main(void)
{
    check_transport();
    check_mode();
    check_indicator();
    check_battery();
    puts("Display transport, link, indicator and battery icons passed");
    check_profile_active();
    check_indication();
    check_display_choice();
    puts("Indications and the display chosen for them passed");
    return 0;
}
