/* Which connection mode a byte or the switch on the back stands for, built
 * for and run on the build machine. */
#include "system/connection_mode.h"
#include <assert.h>
#include <stdio.h>

/* The mode a byte stands for, CONNECTION_NONE when it names none. */
static ConnectionMode named_mode(unsigned byte)
{
    static const ConnectionMode modes[] = {
        [1] = CONNECTION_DONGLE,    [2] = CONNECTION_BLUETOOTH, [3] = CONNECTION_DONGLE,
        [4] = CONNECTION_BLUETOOTH, [5] = CONNECTION_SWITCH,    [6] = CONNECTION_FLASHPLAY,
    };
    return byte < sizeof modes / sizeof *modes ? modes[byte] : CONNECTION_NONE;
}

static void check_normalize(void)
{
    for (unsigned byte = 0; byte < 256; ++byte) {
        ConnectionMode named = named_mode(byte);
        ConnectionMode mode = normalize_mode(byte);
        assert(mode == (named == CONNECTION_NONE ? CONNECTION_DONGLE : named));
        assert(normalize_mode(mode) == mode);
    }
}

static void check_resolve(void)
{
    static const ConnectionMode stored[] = {CONNECTION_DONGLE, CONNECTION_BLUETOOTH,
                                            CONNECTION_SWITCH, CONNECTION_FLASHPLAY};
    for (unsigned i = 0; i < sizeof stored / sizeof *stored; ++i)
        for (unsigned byte = 0; byte < 256; ++byte) {
            ModeChange change = resolve_mode(stored[i], byte);
            assert(change.mode == named_mode(byte));
            if (change.mode == CONNECTION_NONE)
                assert(change.status == MODE_INVALID);
            else
                assert(change.status == (change.mode == stored[i] ? MODE_SAME : MODE_CHANGED));
        }
}

static void check_switch(void)
{
    for (unsigned current = 0; current <= CONNECTION_LAST; ++current) {
        assert(mode_for_switch(SWITCH_AT_DONGLE, current) == CONNECTION_DONGLE);
        assert(mode_for_switch(SWITCH_AT_NS, current) == CONNECTION_SWITCH);
        assert(mode_for_switch(SWITCH_AT_BLUETOOTH, current) ==
               (current == CONNECTION_FLASHPLAY ? CONNECTION_FLASHPLAY : CONNECTION_BLUETOOTH));

        /* Between two positions, and what else three bits can hold. */
        assert(mode_for_switch(SWITCH_UNREAD, current) == current);
        for (unsigned position = SWITCH_AT_NS + 1; position < 8; ++position)
            assert(mode_for_switch(position, current) == current);
    }
}

int main(void)
{
    check_normalize();
    check_resolve();
    puts("Stored and requested connection modes, aliases and unknown bytes passed");
    check_switch();
    puts("Switch positions passed");
    return 0;
}
