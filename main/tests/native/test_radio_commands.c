/* What the radio chip's commands do through output_command(): the changes
 * they queue, the calls they make, the lines they trace, and what short and
 * empty payloads and unknown commands do. The settings queue is the real one;
 * the rest of the app is stood in for here and records what it is asked. */
#include "protocol/radio_commands.h"
#include "base/trace.h"
#include "protocol/command.h"
#include "protocol/signals.h"
#include "system/change_queue.h"
#include "system/live_records.h"
#include "system/pairing.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* What the stand-ins were asked since the last forget(). */
static struct {
    unsigned signal_pairing, reset_pairing, restart_pairing;
    unsigned status_flags;
    bool flags;
    unsigned global_updates;
    GlobalConfig global;
    SavePolicy save;
    unsigned trigger_types;
    uint8_t trigger_type[SIDES];
    unsigned traces;
    char trace[128];
} seen;

static DeviceStatus status;
static Settings current;

bool trace_wanted(TraceFlag flag)
{
    (void)flag;
    return false;
}

uint16_t trace_flags(void)
{
    return 0;
}

void trace_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(seen.trace, sizeof seen.trace, format, args);
    va_end(args);
    ++seen.traces;
}

void trace_output(const char *format, ...)
{
    (void)format;
}

void queue_notice(const char *format, ...)
{
    (void)format;
}

const DeviceStatus *device_status(void)
{
    return &status;
}

void status_flags(bool flags)
{
    ++seen.status_flags;
    seen.flags = flags;
}

const Settings *settings(void)
{
    return &current;
}

void update_global(const GlobalConfig *config, SavePolicy save)
{
    ++seen.global_updates;
    seen.global = *config;
    seen.save = save;
}

void set_trigger_type(Side side, uint8_t type)
{
    assert(side < SIDES);
    ++seen.trigger_types;
    seen.trigger_type[side] = type;
}

void signal_pairing(void)
{
    ++seen.signal_pairing;
}

void reset_current_pairing(void)
{
    ++seen.reset_pairing;
}

void restart_pairing(void)
{
    ++seen.restart_pairing;
}

static void forget(void)
{
    memset(&seen, 0, sizeof seen);
}

static void send(uint8_t command, const uint8_t *data, uint8_t size)
{
    output_command(command, data, size);
}

static void send_byte(uint8_t command, uint8_t value)
{
    send(command, &value, 1);
}

static bool traced(const char *line)
{
    return seen.traces && !strcmp(seen.trace, line);
}

/* Nothing was asked of the app and nothing queued. */
static void expect_nothing(void)
{
    assert(!seen.signal_pairing && !seen.reset_pairing && !seen.restart_pairing);
    assert(!seen.status_flags && !seen.global_updates && !seen.trigger_types);
    Change change;
    assert(!change_queue_take(&change));
}

static void expect_change(ChangeOp operation, uint8_t source, uint8_t value)
{
    Change change;
    assert(change_queue_take(&change));
    assert(change.operation == operation && change.source == source && change.value == value);
}

/* The mode each ID asks for, from ID 1 on; CONNECTION_NONE where there is
 * none. */
static ConnectionMode mode_for(unsigned raw)
{
    switch (raw) {
        case 1:
        case 17:
        case 33:
            return CONNECTION_DONGLE;
        case 2:
        case 49:
            return CONNECTION_BLUETOOTH;
        case 3:
        case 34:
            return CONNECTION_DONGLE_ALIAS;
        case 4:
        case 50:
            return CONNECTION_BLUETOOTH_ALIAS;
        case 5:
        case 19:
        case 51:
            return CONNECTION_SWITCH;
        case 6:
        case 52:
            return CONNECTION_FLASHPLAY;
        default:
            return CONNECTION_NONE;
    }
}

static void check_mode(void)
{
    change_queue_init();
    set_dry_run(false);
    forget();

    /* An empty payload is turned down. */
    uint8_t data[] = {2, 0xee};
    send(RADIO_CMD_MODE, data, 0);
    assert(traced("mbx L Mode bad plen0"));
    expect_nothing();

    for (unsigned raw = 1; raw < 256; ++raw) {
        forget();
        send_byte(RADIO_CMD_MODE, raw);
        ConnectionMode mode = mode_for(raw);
        char line[64];
        if (mode == CONNECTION_NONE) {
            snprintf(line, sizeof line, "mbx L Mode raw%02X bad", raw);
            assert(traced(line));
            expect_nothing();
        } else {
            snprintf(line, sizeof line, "mbx L Mode raw%02X p%u", raw, mode);
            assert(traced(line));
            expect_change(SET_MODE, 0, mode);
            expect_nothing();
        }
    }

    /* Bytes after the first are not read. */
    forget();
    send(RADIO_CMD_MODE, data, sizeof data);
    expect_change(SET_MODE, 0, CONNECTION_BLUETOOTH);
    expect_nothing();
    puts("Radio mode commands passed");
}

/* ID 0 starts pairing: on the dongle or the cable the display is told,
 * otherwise the pairing of the mode is forgotten and the radio restarted. */
static void check_pairing(void)
{
    change_queue_init();
    set_dry_run(false);
    for (unsigned mode = CONNECTION_NONE; mode <= CONNECTION_LAST; ++mode)
        for (unsigned transport = TRANSPORT_CABLE; transport <= TRANSPORT_INJECTED; ++transport) {
            status.mode = mode;
            status.transport = transport;
            forget();
            send_byte(RADIO_CMD_MODE, 0);
            assert(traced("mbx L Mode raw00 pair dry0"));
            bool signal = on_dongle(mode) || transport == TRANSPORT_CABLE;
            assert(seen.signal_pairing == signal);
            assert(seen.reset_pairing == !signal && seen.restart_pairing == !signal);
            Change change;
            assert(!change_queue_take(&change));
        }
    status = (DeviceStatus){0};
    puts("Radio pairing commands passed");
}

static void check_dry_mode(void)
{
    change_queue_init();
    set_dry_run(true);
    assert(dry_run());
    forget();

    /* A mode is traced, once for as long as it repeats, and not asked for. */
    send_byte(RADIO_CMD_MODE, 2);
    assert(seen.traces == 1 && traced("mbx L Mode raw02 p2"));
    send_byte(RADIO_CMD_MODE, 2);
    assert(seen.traces == 1);
    send_byte(RADIO_CMD_MODE, 0);
    assert(seen.traces == 2 && traced("mbx L Mode raw00 pair dry1"));
    send_byte(RADIO_CMD_MODE, 0);
    assert(seen.traces == 2);
    send_byte(RADIO_CMD_MODE, 2);
    assert(seen.traces == 3 && traced("mbx L Mode raw02 p2"));
    /* One that names no mode is traced every time and does not count. */
    send_byte(RADIO_CMD_MODE, 7);
    send_byte(RADIO_CMD_MODE, 7);
    assert(seen.traces == 5 && traced("mbx L Mode raw07 bad"));
    send_byte(RADIO_CMD_MODE, 2);
    assert(seen.traces == 5);
    expect_nothing();

    /* Starting a dry run again forgets the last one. */
    set_dry_run(true);
    assert(traced("mbx L DryRun 1"));
    unsigned before = seen.traces;
    send_byte(RADIO_CMD_MODE, 2);
    assert(seen.traces == before + 1);
    expect_nothing();

    set_dry_run(false);
    assert(!dry_run() && traced("mbx L DryRun 0"));
    send_byte(RADIO_CMD_MODE, 2);
    expect_change(SET_MODE, 0, CONNECTION_BLUETOOTH);
    expect_nothing();
    puts("Radio mode commands in a dry run passed");
}

static void check_reset(void)
{
    change_queue_init();
    set_dry_run(false);
    forget();
    uint8_t data[] = {2};
    send(RADIO_CMD_RESET, data, 0);
    assert(!seen.traces);
    expect_nothing();

    for (unsigned kind = 0; kind < 256; ++kind) {
        forget();
        send_byte(RADIO_CMD_RESET, kind);
        char line[64];
        snprintf(line, sizeof line, "mbx L Factory kind%u dry0", kind);
        assert(traced(line));
        if (kind == 2)
            expect_change(RESET_SETTINGS, 0, RESET_WITH_CALIBRATION);
        else if (kind == 1)
            expect_change(RESET_SETTINGS, 0, RESET_PROFILES);
        expect_nothing();
    }

    /* A dry run traces a kind once for as long as it repeats. */
    set_dry_run(true);
    forget();
    send_byte(RADIO_CMD_RESET, 2);
    send_byte(RADIO_CMD_RESET, 2);
    assert(seen.traces == 1 && traced("mbx L Factory kind2 dry1"));
    send_byte(RADIO_CMD_RESET, 1);
    send_byte(RADIO_CMD_RESET, 2);
    assert(seen.traces == 3 && traced("mbx L Factory kind2 dry1"));
    expect_nothing();
    set_dry_run(false);
    puts("Radio reset commands passed");
}

static void check_slot(void)
{
    change_queue_init();
    for (unsigned dry = 0; dry < 2; ++dry) {
        set_dry_run(dry);
        for (unsigned selected = 0; selected < SLOT_COUNT; ++selected) {
            current.slot = selected;
            forget();
            uint8_t data[] = {(selected + 1) % SLOT_COUNT};
            send(RADIO_CMD_SLOT, data, 0);
            assert(!seen.traces);
            expect_nothing();

            for (unsigned slot = 0; slot < 256; ++slot) {
                forget();
                send_byte(RADIO_CMD_SLOT, slot);
                char line[64];
                snprintf(line, sizeof line, "mbx L Cfg s%u a%u", slot, selected);
                assert(traced(line));
                /* The dry run does not hold back a slot. */
                if (slot < SLOT_COUNT && slot != selected)
                    expect_change(SELECT_SLOT, 0, slot);
                expect_nothing();
            }
        }
    }
    current.slot = 0;
    set_dry_run(false);
    puts("Radio slot commands passed");
}

static void check_sleep_minutes(void)
{
    change_queue_init();
    for (unsigned i = 0; i < sizeof current.global; ++i)
        ((uint8_t *)&current.global)[i] = i * 7;
    for (unsigned dry = 0; dry < 2; ++dry) {
        set_dry_run(dry);
        forget();
        uint8_t data[] = {9};
        send(RADIO_CMD_SLEEP_MINUTES, data, 0);
        assert(!seen.traces);
        expect_nothing();

        for (unsigned minutes = 0; minutes < 256; ++minutes) {
            forget();
            send_byte(RADIO_CMD_SLEEP_MINUTES, minutes);
            char line[64];
            snprintf(line, sizeof line, "mbx L Sleep %u", minutes);
            assert(traced(line));
            /* The rest of the settings stays as it is. */
            GlobalConfig expected = current.global;
            expected.sleep_minutes = minutes;
            assert(seen.global_updates == 1 && seen.save == SAVE_LATER);
            assert(!memcmp(&seen.global, &expected, sizeof expected));
            seen.global_updates = 0;
            expect_nothing();
        }
    }
    memset(&current.global, 0, sizeof current.global);
    set_dry_run(false);
    puts("Radio sleep commands passed");
}

static void check_grip_level(void)
{
    change_queue_init();
    for (unsigned dry = 0; dry < 2; ++dry) {
        set_dry_run(dry);
        forget();
        uint8_t data[] = {40};
        send(RADIO_CMD_GRIP_LEVEL, data, 0);
        assert(traced("0x34 ERR plen=0"));
        expect_nothing();

        for (unsigned level = 0; level < 256; ++level) {
            current.slot = level % 6;
            forget();
            send_byte(RADIO_CMD_GRIP_LEVEL, level);
            unsigned cut = level > 100 ? 100 : level;
            char line[64];
            snprintf(line, sizeof line, "0x34 Vib L%u→%u s%u", cut, cut, current.slot);
            assert(traced(line));
            Change change;
            assert(change_queue_take(&change) && change.operation == EDIT_MAPPING);
            assert(change.edit.operation == LOCAL_EDIT_GRIP && change.edit.slot == current.slot &&
                   change.edit.source == cut && change.edit.target == 0);
            expect_nothing();
        }
    }
    current.slot = 0;
    set_dry_run(false);
    puts("Radio grip level commands passed");
}

static void check_trigger_types(void)
{
    change_queue_init();
    set_dry_run(false);
    uint8_t data[] = {1, 2};
    for (uint8_t size = 0; size < 2; ++size) {
        forget();
        send(RADIO_CMD_TRIGGER_TYPE, data, size);
        char line[64];
        snprintf(line, sizeof line, "0x35 ERR plen%u", size);
        assert(traced(line));
        expect_nothing();
    }

    for (unsigned dry = 0; dry < 2; ++dry) {
        set_dry_run(dry);
        for (unsigned left = 0; left < 8; ++left)
            for (unsigned right = 0; right < 8; ++right) {
                forget();
                uint8_t types[] = {left, right, 0xff};
                send(RADIO_CMD_TRIGGER_TYPE, types, sizeof types);
                char line[64];
                if (left > 5 || right > 5) {
                    snprintf(line, sizeof line, "0x35 ERR type l%u r%u", left, right);
                    assert(traced(line));
                    expect_nothing();
                    continue;
                }
                snprintf(line, sizeof line, "0x35 TrigType l%u r%u dry%u", left, right, dry);
                assert(traced(line));
                if (!dry) {
                    assert(seen.trigger_types == 2 && seen.trigger_type[LEFT] == left &&
                           seen.trigger_type[RIGHT] == right);
                    seen.trigger_types = 0;
                }
                expect_nothing();
            }
    }
    set_dry_run(false);
    puts("Radio trigger type commands passed");
}

/* Send RADIO_CMD_LINK_FLAGS n times with this payload. */
static void send_flags(unsigned n, uint8_t flags, uint8_t size)
{
    uint8_t data[] = {flags};
    for (unsigned i = 0; i < n; ++i)
        send(RADIO_CMD_LINK_FLAGS, data, size);
}

/* Only every 50th command is looked at, and only a change of its byte is
 * passed on. The count starts at zero and every block below sends a multiple
 * of 50. */
static void check_link_flags(void)
{
    change_queue_init();
    set_dry_run(false);
    forget();
    send_flags(49, 1, 1);
    assert(!seen.status_flags);
    send_flags(1, 1, 1);
    assert(seen.status_flags == 1 && seen.flags);

    forget();
    send_flags(100, 1, 1);
    assert(!seen.status_flags);

    /* What the 49 before carried counts for nothing. */
    send_flags(49, 0, 1);
    send_flags(1, 1, 1);
    assert(!seen.status_flags);
    send_flags(49, 1, 1);
    send_flags(1, 0, 1);
    assert(seen.status_flags == 1 && !seen.flags);

    /* Any change of the byte is passed on, also from one set of flags to
     * another. */
    forget();
    send_flags(50, 3, 1);
    assert(seen.status_flags == 1 && seen.flags);
    send_flags(50, 5, 1);
    assert(seen.status_flags == 2 && seen.flags);

    /* A dry run changes nothing here. */
    set_dry_run(true);
    forget();
    send_flags(50, 0, 1);
    assert(seen.status_flags == 1 && !seen.flags);
    set_dry_run(false);

    /* An empty payload is traced and turned down, and does not count towards
     * the 50th: data[0] is not read. */
    forget();
    send_flags(50, 7, 0);
    assert(seen.traces == 50 && traced("0x04 ERR plen0"));
    expect_nothing();
    send_flags(49, 7, 1);
    send_flags(20, 7, 0);
    assert(!seen.status_flags);
    send_flags(1, 7, 1);
    assert(seen.status_flags == 1 && seen.flags);
    assert(!seen.global_updates && !seen.trigger_types && !seen.signal_pairing);
    Change change;
    assert(!change_queue_take(&change));
    puts("Radio link flag commands passed");
}

/* RADIO_CMD_VERSION keeps a version that nothing reads, so what shows is that
 * a whole report does nothing else and a short one is traced and turned
 * down. */
static void check_version(void)
{
    change_queue_init();
    set_dry_run(false);
    forget();
    uint8_t data[] = {1, 7, 2, 0xee};
    send(RADIO_CMD_VERSION, data, 3);
    send(RADIO_CMD_VERSION, data, sizeof data);
    data[0] = 0;
    send(RADIO_CMD_VERSION, data, 3);
    assert(!seen.traces);
    expect_nothing();

    for (uint8_t size = 0; size < 3; ++size) {
        forget();
        send(RADIO_CMD_VERSION, data, size);
        char line[64];
        snprintf(line, sizeof line, "0x00 ERR plen%u", size);
        assert(seen.traces == 1 && traced(line));
        expect_nothing();
    }
    puts("Radio version reports passed");
}

/* A command output_command() does not know does nothing, whatever it
 * carries. */
static void check_unknown(void)
{
    change_queue_init();
    uint8_t data[32];
    for (unsigned i = 0; i < sizeof data; ++i)
        data[i] = i;
    for (unsigned dry = 0; dry < 2; ++dry) {
        set_dry_run(dry);
        for (unsigned command = 0; command < 256; ++command) {
            switch (command) {
                case RADIO_CMD_VERSION:
                case RADIO_CMD_LINK_FLAGS:
                case RADIO_CMD_MODE:
                case RADIO_CMD_SLOT:
                case RADIO_CMD_SLEEP_MINUTES:
                case RADIO_CMD_GRIP_LEVEL:
                case RADIO_CMD_TRIGGER_TYPE:
                case RADIO_CMD_RESET:
                    continue;
                default:
                    break;
            }
            forget();
            send(command, data, sizeof data);
            send(command, data, 0);
            assert(!seen.traces);
            expect_nothing();
        }
    }
    set_dry_run(false);
    puts("Unknown radio commands passed");
}

int main(void)
{
    check_mode();
    check_pairing();
    check_dry_mode();
    check_reset();
    check_slot();
    check_sleep_minutes();
    check_grip_level();
    check_trigger_types();
    check_link_flags();
    check_version();
    check_unknown();
    return 0;
}
